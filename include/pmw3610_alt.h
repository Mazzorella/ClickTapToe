/*
 * Copyright (c) 2026 ClickTapToe contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>

#include <zephyr/device.h>

/**
 * @brief Whether the PMW3610 finished init and is reporting motion.
 *
 * False while the driver is initializing or re-initializing, for example
 * while the sensor cable is unplugged.
 */
bool pmw3610_alt_is_ready(const struct device *dev);
