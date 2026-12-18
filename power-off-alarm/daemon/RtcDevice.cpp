/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "RtcDevice.h"

#define LOG_TAG "QcomPowerOffAlarm"
#include <android-base/file.h>
#include <android-base/logging.h>

#include <dirent.h>
#include <fcntl.h>
#include <linux/rtc.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <cstring>

namespace {

constexpr char kRtcClass[] = "/sys/class/rtc";

bool HasWakealarm(const std::string& name) {
    const std::string path = std::string(kRtcClass) + "/" + name + "/wakealarm";
    return access(path.c_str(), F_OK) == 0;
}

bool IsHctosys(const std::string& name) {
    std::string value;
    const std::string path = std::string(kRtcClass) + "/" + name + "/hctosys";
    return android::base::ReadFileToString(path, &value) && value.find('1') != std::string::npos;
}

int64_t TimeFromRtc(const struct rtc_time& rt) {
    struct tm tm = {};
    tm.tm_sec = rt.tm_sec;
    tm.tm_min = rt.tm_min;
    tm.tm_hour = rt.tm_hour;
    tm.tm_mday = rt.tm_mday;
    tm.tm_mon = rt.tm_mon;
    tm.tm_year = rt.tm_year;
    tm.tm_isdst = 0;
    return timegm(&tm);
}

struct rtc_time RtcFromTime(int64_t seconds) {
    struct tm tm = {};
    const time_t t = static_cast<time_t>(seconds);
    gmtime_r(&t, &tm);
    struct rtc_time rt = {};
    rt.tm_sec = tm.tm_sec;
    rt.tm_min = tm.tm_min;
    rt.tm_hour = tm.tm_hour;
    rt.tm_mday = tm.tm_mday;
    rt.tm_mon = tm.tm_mon;
    rt.tm_year = tm.tm_year;
    return rt;
}

}  // namespace

std::optional<std::string> FindAlarmRtcDev() {
    std::string with_alarm;
    std::string synced;
    std::unique_ptr<DIR, decltype(&closedir)> dir(opendir(kRtcClass), closedir);
    if (dir) {
        while (dirent* entry = readdir(dir.get())) {
            if (entry->d_name[0] == '.') continue;
            const std::string name = entry->d_name;
            if (!HasWakealarm(name)) continue;
            if (with_alarm.empty()) with_alarm = name;
            if (IsHctosys(name)) synced = name;
        }
    }
    const std::string chosen = !synced.empty() ? synced : with_alarm;
    if (!chosen.empty()) {
        return "/dev/" + chosen;
    }
    if (access("/dev/rtc0", F_OK) == 0) {
        return "/dev/rtc0";
    }
    return std::nullopt;
}

std::optional<RtcDevice> RtcDevice::Open() {
    const auto path = FindAlarmRtcDev();
    if (!path) {
        LOG(ERROR) << "No RTC with an alarm";
        return std::nullopt;
    }
    android::base::unique_fd fd(open(path->c_str(), O_RDWR | O_CLOEXEC));
    if (fd.get() < 0) {
        PLOG(ERROR) << "open " << *path;
        return std::nullopt;
    }
    LOG(INFO) << "Using " << *path;
    return RtcDevice(std::move(fd));
}

std::optional<int64_t> RtcDevice::ReadSeconds() const {
    struct rtc_time rt = {};
    if (ioctl(fd_.get(), RTC_RD_TIME, &rt) < 0) {
        PLOG(ERROR) << "RTC_RD_TIME";
        return std::nullopt;
    }
    return TimeFromRtc(rt);
}

std::optional<int64_t> RtcDevice::ReadAlarmSeconds() const {
    struct rtc_wkalrm alarm = {};
    if (ioctl(fd_.get(), RTC_WKALM_RD, &alarm) < 0) {
        PLOG(ERROR) << "RTC_WKALM_RD";
        return std::nullopt;
    }
    if (!alarm.enabled) return std::nullopt;
    return TimeFromRtc(alarm.time);
}

bool RtcDevice::SetAlarmSeconds(int64_t rtc_seconds) const {
    struct rtc_wkalrm alarm = {};
    alarm.time = RtcFromTime(rtc_seconds);
    alarm.enabled = 1;
    if (ioctl(fd_.get(), RTC_WKALM_SET, &alarm) < 0) {
        PLOG(ERROR) << "RTC_WKALM_SET";
        return false;
    }
    return true;
}

bool RtcDevice::ClearAlarm() const {
    // The RTC core rejects a zeroed rtc_time before the driver sees
    // enabled. pm8xxx disables the alarm and then stores this time.
    struct rtc_wkalrm alarm = {};
    alarm.time.tm_year = 70;
    alarm.time.tm_mday = 1;
    if (ioctl(fd_.get(), RTC_WKALM_SET, &alarm) < 0) {
        PLOG(ERROR) << "RTC_WKALM_SET clear";
        return false;
    }
    return true;
}
