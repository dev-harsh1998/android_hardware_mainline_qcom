# AGENTS.md - hardware/mainline/qcom/power-off-alarm

Agents must read this file before touching this component.

## Contract

DeskClock sends an explicit broadcast to package
`com.qualcomm.qti.poweroffalarm`.

| Action | Extra |
|---|---|
| `org.codeaurora.poweroffalarm.action.SET_ALARM` | `time` (`long`, wall-clock ms) |
| `org.codeaurora.poweroffalarm.action.CANCEL_ALARM` | `time` (`long`, wall-clock ms) |

The receiver requires `org.codeaurora.permission.POWER_OFF_ALARM`, which
this app declares as a dangerous permission. Do not rename the package,
the actions, or the extra. DeskClock hardcodes them.

## Rules

- This component supports both downstream and mainline kernels intentionally.
- The app does not open the RTC or `/mnt/vendor/persist`. The daemon does
  the RTC ioctl. A coredomain app cannot be given the persist file.
- Program the RTC from the wall-clock delta added to the RTC's own
  reading. Do not assume the RTC is synchronized to the wall clock.
- One RTC alarm. Cancel must not clear a different stored time.
- `vendor.poweroffalarm-charger` runs only in charger mode. Starting it
  during a normal boot reboots the phone when the alarm fires.
- `wait` uses `KernelLogger`. The rc line `file /dev/kmsg w` is what
  libbase reads. Do not drop it, and keep the `kmsg_device` allow.
- `vendor.alarm.advance_ms` is the early-arm interval. The default is
  90000. An alarm inside that window is rejected and leaves the previous
  RTC alarm in place.
- Power-on from a full shutdown is a property of the RTC driver, not of
  this daemon. Do not add a per-SoC branch for it.
- Mainline `drivers/rtc/rtc-pm8xxx.c` applies `offset` inside `read_time`
  and `set_alarm`. Do not subtract that offset again. `RTC_WKALM_SET` with
  `enabled` set writes `alarm_en`. The chardev in that tree does not
  require `CAP_WAKE_ALARM` for the ioctl. `CLOCK_REALTIME_ALARM` still does,
  so the charger waiter keeps the capability.
- The socket mode is 666 because the client is an app uid. SELinux is
  what limits the connection. To get rid of socket communication,
  create and use an new stable AIDL interface named
  `vendor.mainline.qcom.poweroffalarm`.
- `poweroffalarm_app` must be allowed to find `app_api_service`.
  `app_domain()` does not grant that. Without it,
  `ActivityThread.attach` crashes and the receiver never runs.
- The app is `levelFrom=all`, so its process has MLS categories and the
  daemon is `s0`. `poweroffalarm` is `mlstrustedsubject` and
  `poweroffalarm_socket` is `mlstrustedobject`. Do not drop either, and
  do not make the app `mlstrustedsubject`.
- Clearing the RTC alarm must pass a valid `rtc_time` with `enabled`
  clear. A zeroed `rtc_time` is `EINVAL` in the RTC core.

## Paths

Relative to the AOSP tree root.

| What | Path |
|---|---|
| Daemon and scheduling rules | `hardware/mainline/qcom/power-off-alarm/daemon/` |
| DeskClock client | `hardware/mainline/qcom/power-off-alarm/app/` |
| Install switch | `device/mainline/qcom-common/optional/power-off-alarm/` |
| Policy, installed with the switch | `hardware/mainline/qcom/power-off-alarm/sepolicy/vendor/` |
