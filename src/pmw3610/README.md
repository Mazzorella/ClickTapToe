# PMW3610 driver

This is ClickTapToe's copy of the PMW3610 trackball sensor driver. It started
as [badjeff/zmk-pmw3610-driver](https://github.com/badjeff/zmk-pmw3610-driver)
at commit `44b4a76b74d293a93cec4ccb7e04cb8d29c10f93` (MIT). It keeps that
driver's `pixart,pmw3610-alt` compatible and `CONFIG_PMW3610_ALT_*` options,
so it must not be built together with the upstream module.

The binding is in `dts/bindings/input/pixart,pmw3610-alt.yaml`, and
`include/pmw3610_alt.h` is the API the status LED uses.

## Changes from upstream

The sensor stores its resolution and axis orientation (`swap-xy`, `invert-y`)
in a register that cannot be read back, and it forgets them when it loses
power. Upstream only configures the sensor once at boot, so after a cable
replug the pointer moved in the wrong direction until the XIAO rebooted. If
the sensor was missing at boot, the driver gave up for good.

- A failed init retries from the power-up reset every
  `CONFIG_PMW3610_ALT_INIT_RETRY_MS` (default 1000 ms) until it succeeds.
- Every `CONFIG_PMW3610_ALT_HEALTH_CHECK_MS` (default 1000 ms) the driver
  reads the product ID. If the sensor stops answering, it stops reporting and
  runs the full init again once the sensor is back. If it answers, the
  resolution and orientation register is rewritten, so even a power loss too
  short to see is fixed within one interval.
- The optional `reset-gpios` property pulses the sensor's NRESET line at the
  start of every init.
- CPI changed at runtime through the sensor attribute API is kept across
  re-inits.
- `pmw3610_alt_is_ready()` reports whether the sensor is initialized.
