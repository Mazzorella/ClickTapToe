/*
 * Copyright (c) 2026 ClickTapToe contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT clicktaptoe_as5600_scroll

#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(clicktaptoe_as5600_scroll, CONFIG_CLICKTAPTOE_AS5600_SCROLL_LOG_LEVEL);

#define AS5600_RAW_ANGLE_REGISTER 0x0C
#define AS5600_STATUS_REGISTER 0x0B
#define AS5600_COUNTS_PER_REV 4096
#define AS5600_HALF_REV_COUNTS (AS5600_COUNTS_PER_REV / 2)

#define AS5600_STATUS_MH_BIT 3
#define AS5600_STATUS_ML_BIT 4
#define AS5600_STATUS_MD_BIT 5
#define AS5600_STATUS_MAGNET_MASK                                                                  \
    (BIT(AS5600_STATUS_MH_BIT) | BIT(AS5600_STATUS_ML_BIT) | BIT(AS5600_STATUS_MD_BIT))

struct as5600_scroll_config {
    struct i2c_dt_spec i2c;
    uint16_t poll_ms;
    uint16_t deadband;
    uint16_t steps_per_rotation;
    bool invert;
};

struct as5600_scroll_data {
    const struct device *dev;
    struct k_work_delayable poll_work;
    int16_t last_position;
    /* Rotation not yet reported, in raw counts * steps-per-rotation, so one
     * scroll step is exactly AS5600_COUNTS_PER_REV.
     */
    int32_t pending;
    int last_error;
    uint8_t last_status;
    bool has_position;
    bool has_status;
    bool has_error;
};

static void as5600_scroll_record_error(struct as5600_scroll_data *data, const char *message,
                                       int err) {
    if (!data->has_error || data->last_error != err) {
        LOG_WRN("%s: %d", message, err);
    }

    data->has_error = true;
    data->last_error = err;
}

static int as5600_scroll_read_status(const struct device *dev, uint8_t *status) {
    const struct as5600_scroll_config *config = dev->config;

    return i2c_reg_read_byte_dt(&config->i2c, AS5600_STATUS_REGISTER, status);
}

static int as5600_scroll_check_status(const struct device *dev) {
    struct as5600_scroll_data *data = dev->data;
    uint8_t status;
    int err = as5600_scroll_read_status(dev, &status);

    if (err) {
        as5600_scroll_record_error(data, "Failed to read AS5600 status", err);
        return err;
    }

    uint8_t magnet_status = status & AS5600_STATUS_MAGNET_MASK;
    bool status_changed = !data->has_status || magnet_status != data->last_status;

    data->has_status = true;
    data->last_status = magnet_status;

    if (!(status & BIT(AS5600_STATUS_MD_BIT))) {
        if (status_changed) {
            LOG_WRN("AS5600 magnet not detected");
        }
        return -ENODATA;
    }

    if (status & BIT(AS5600_STATUS_MH_BIT)) {
        if (status_changed) {
            LOG_WRN("AS5600 magnet too strong");
        }
        return -ENODATA;
    }

    if (status & BIT(AS5600_STATUS_ML_BIT)) {
        if (status_changed) {
            LOG_WRN("AS5600 magnet too weak");
        }
        return -ENODATA;
    }

    return 0;
}

static int as5600_scroll_read_position(const struct device *dev, uint16_t *position) {
    const struct as5600_scroll_config *config = dev->config;
    uint8_t buffer[2] = {0};
    int err = i2c_burst_read_dt(&config->i2c, AS5600_RAW_ANGLE_REGISTER, buffer, sizeof(buffer));

    if (!err) {
        *position = sys_get_be16(buffer) & 0x0FFF;
    }

    return err;
}

static int as5600_scroll_update(const struct device *dev) {
    struct as5600_scroll_data *data = dev->data;
    const struct as5600_scroll_config *config = dev->config;
    uint16_t position;
    int err = as5600_scroll_check_status(dev);

    if (err) {
        data->has_position = false;
        return err;
    }

    err = as5600_scroll_read_position(dev, &position);
    if (err) {
        as5600_scroll_record_error(data, "Failed to read AS5600 angle", err);
        return err;
    }

    data->has_error = false;

    if (!data->has_position) {
        data->last_position = position;
        data->has_position = true;
        return 0;
    }

    int16_t delta = (int16_t)position - data->last_position;

    if (delta > AS5600_HALF_REV_COUNTS) {
        delta -= AS5600_COUNTS_PER_REV;
    } else if (delta < -AS5600_HALF_REV_COUNTS) {
        delta += AS5600_COUNTS_PER_REV;
    }

    data->last_position = position;

    if (delta == 0 || abs(delta) <= config->deadband) {
        return 0;
    }

    data->pending += (config->invert ? -delta : delta) * config->steps_per_rotation;

    LOG_DBG("position %u delta %d pending %d", position, delta, data->pending);
    return 0;
}

/*
 * Report the wheel as relative REL_WHEEL steps straight to ZMK's input
 * listener. Going through a sensor-rotate binding with &msc instead queued a
 * press and a release per step; spinning the wheel fast overflowed that queue,
 * dropped releases, and left the host scrolling forever.
 */
static void as5600_scroll_poll(struct k_work *work) {
    struct k_work_delayable *delayable = k_work_delayable_from_work(work);
    struct as5600_scroll_data *data = CONTAINER_OF(delayable, struct as5600_scroll_data, poll_work);
    const struct device *dev = data->dev;
    const struct as5600_scroll_config *config = dev->config;

    (void)as5600_scroll_update(dev);

    /* Truncating toward zero keeps the remainder, so after each step the wheel
     * must turn one full step in either direction before the next report and
     * sensor jitter cannot make it flicker.
     */
    int32_t steps = data->pending / AS5600_COUNTS_PER_REV;

    if (steps != 0) {
        data->pending -= steps * AS5600_COUNTS_PER_REV;
        input_report_rel(dev, INPUT_REL_WHEEL, steps, true, K_NO_WAIT);
    }

    k_work_schedule(&data->poll_work, K_MSEC(config->poll_ms));
}

static int as5600_scroll_init(const struct device *dev) {
    struct as5600_scroll_data *data = dev->data;
    const struct as5600_scroll_config *config = dev->config;

    if (!i2c_is_ready_dt(&config->i2c)) {
        LOG_ERR("I2C device is not ready");
        return -ENODEV;
    }

    data->dev = dev;
    k_work_init_delayable(&data->poll_work, as5600_scroll_poll);
    k_work_schedule(&data->poll_work, K_MSEC(config->poll_ms));

    return 0;
}

#define AS5600_SCROLL_DEFINE(n)                                                                    \
    static struct as5600_scroll_data as5600_scroll_data_##n;                                       \
    static const struct as5600_scroll_config as5600_scroll_config_##n = {                          \
        .i2c = I2C_DT_SPEC_INST_GET(n),                                                            \
        .poll_ms = DT_INST_PROP(n, poll_ms),                                                       \
        .deadband = DT_INST_PROP(n, deadband),                                                     \
        .steps_per_rotation = DT_INST_PROP(n, steps_per_rotation),                                 \
        .invert = DT_INST_PROP(n, invert),                                                         \
    };                                                                                             \
    DEVICE_DT_INST_DEFINE(n, as5600_scroll_init, NULL, &as5600_scroll_data_##n,                    \
                          &as5600_scroll_config_##n, POST_KERNEL,                                  \
                          CONFIG_CLICKTAPTOE_AS5600_SCROLL_INIT_PRIORITY, NULL);

DT_INST_FOREACH_STATUS_OKAY(AS5600_SCROLL_DEFINE)
