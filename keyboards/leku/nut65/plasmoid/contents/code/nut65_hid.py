#!/usr/bin/env python3
"""VIA Raw HID helper for Weikav / LEKU NUT65 (USB and 2.4G Wireless).

Uses only the Python standard library over Linux /dev/hidraw*.
"""

import glob
import json
import os
import select
import sys
import time

VENDOR_ID = "0000342D"
PRODUCT_ID = "0000E51A"
VIA_RDESC_PREFIX = b"\x06\x60\xff\x09\x61"
RAW_EPSIZE = 32

CMD_GET_PROTOCOL_VERSION = 0x01
CMD_CUSTOM_SET_VALUE = 0x07
CMD_CUSTOM_GET_VALUE = 0x08
CMD_CUSTOM_SAVE = 0x09
CMD_UNHANDLED = 0xFF

CH_CUSTOM = 0
CH_RGB_MATRIX = 3

VAL_BL_BRIGHTNESS = 1
VAL_BL_EFFECT = 2
VAL_BL_SPEED = 3
VAL_BL_COLOR = 4

VAL_SLEEP_TIMEOUT = 1
VAL_LB_BRIGHTNESS = 2
VAL_LB_EFFECT = 3
VAL_LB_SPEED = 4
VAL_LB_COLOR = 5
VAL_LOW_LATENCY = 6
VAL_INDICATOR_LEDS = 7
VAL_BATTERY_STATUS = 8


def drain_fd(fd):
    while True:
        ready, _, _ = select.select([fd], [], [], 0)
        if not ready:
            break
        try:
            os.read(fd, 64)
        except BlockingIOError:
            break
        except OSError:
            break


def via_xfer(fd, payload, timeout=0.35):
    drain_fd(fd)
    pkt = bytes([0x00]) + payload + bytes(RAW_EPSIZE - len(payload))
    os.write(fd, pkt)

    cmd = payload[0]
    deadline = time.monotonic() + timeout
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return None
        ready, _, _ = select.select([fd], [], [], remaining)
        if not ready:
            return None
        try:
            resp = os.read(fd, 64)
        except BlockingIOError:
            continue
        if not resp:
            return None
        if resp[0] == CMD_UNHANDLED:
            return resp
        if resp[0] != cmd:
            continue
        if cmd in (CMD_CUSTOM_GET_VALUE, CMD_CUSTOM_SET_VALUE) and len(payload) >= 3:
            if len(resp) < 3 or resp[1] != payload[1] or resp[2] != payload[2]:
                continue
        return resp


def find_candidates():
    candidates = []
    for dev_path in sorted(glob.glob("/dev/hidraw*")):
        name = os.path.basename(dev_path)
        sys_dir = f"/sys/class/hidraw/{name}/device"
        try:
            with open(f"{sys_dir}/uevent", "r", encoding="utf-8", errors="ignore") as f:
                uevent = f.read()
        except OSError:
            continue

        hid_id = ""
        hid_name = ""
        for line in uevent.splitlines():
            if line.startswith("HID_ID="):
                hid_id = line.split("=", 1)[1].upper()
            elif line.startswith("HID_NAME="):
                hid_name = line.split("=", 1)[1]

        if VENDOR_ID not in hid_id or PRODUCT_ID not in hid_id:
            continue

        try:
            with open(f"{sys_dir}/report_descriptor", "rb") as f:
                rdesc = f.read(16)
        except OSError:
            continue

        if not rdesc.startswith(VIA_RDESC_PREFIX):
            continue

        is_2g4 = "2.4G" in hid_name.upper()
        transport = "2.4G" if is_2g4 else "USB"
        # Prefer wired USB first when both cable and 2.4G dongle are attached.
        candidates.append((1 if is_2g4 else 0, dev_path, transport))

    candidates.sort(key=lambda item: item[0])
    return [(path, transport) for _, path, transport in candidates]


def check_2g4_hid_bpf_missing():
    """Return True if a NUT65 2.4G dongle NKRO interface has the unpatched 0x81 0x00 descriptor."""
    for sys_dir in sorted(glob.glob("/sys/class/hidraw/hidraw*/device")):
        try:
            with open(f"{sys_dir}/uevent", "r", encoding="utf-8", errors="ignore") as f:
                uevent = f.read()
        except OSError:
            continue

        hid_id = ""
        for line in uevent.splitlines():
            if line.startswith("HID_ID="):
                hid_id = line.split("=", 1)[1].upper()
                break

        if VENDOR_ID not in hid_id or PRODUCT_ID not in hid_id:
            continue

        try:
            with open(f"{sys_dir}/report_descriptor", "rb") as f:
                rdesc = f.read(64)
        except OSError:
            continue

        if (
            len(rdesc) == 43
            and rdesc[6:10] == b"\x05\x07\x19\x00"
            and rdesc[16:21] == b"\x95\x78\x75\x01\x81"
        ):
            return rdesc[21] == 0x00

    return False


def open_active_device():
    candidates = find_candidates()
    if not candidates:
        return None, None, "disconnected"

    saw_permission_error = False
    for path, transport in candidates:
        try:
            fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)
        except PermissionError:
            saw_permission_error = True
            continue
        except OSError:
            continue

        try:
            resp = via_xfer(fd, bytes([CMD_GET_PROTOCOL_VERSION]), timeout=0.25)
            if resp and resp[0] == CMD_GET_PROTOCOL_VERSION:
                return fd, transport, None
        except OSError:
            pass
        os.close(fd)

    if saw_permission_error:
        return None, None, "permission"
    return None, None, "disconnected"


def custom_get(fd, channel, value_id):
    resp = via_xfer(fd, bytes([CMD_CUSTOM_GET_VALUE, channel, value_id]))
    if not resp or resp[0] != CMD_CUSTOM_GET_VALUE:
        return None
    return resp[3:]


def custom_set(fd, channel, value_id, values, save=False):
    resp = via_xfer(fd, bytes([CMD_CUSTOM_SET_VALUE, channel, value_id] + list(values)))
    if not resp or resp[0] != CMD_CUSTOM_SET_VALUE:
        return False
    if save:
        via_xfer(fd, bytes([CMD_CUSTOM_SAVE, channel]))
    return True


def clamp(val, lo, hi):
    return max(lo, min(hi, int(val)))


def cmd_get():
    fd, transport, err = open_active_device()
    if fd is None:
        return {"connected": False, "error": err or "disconnected"}

    try:
        bl_bri = custom_get(fd, CH_RGB_MATRIX, VAL_BL_BRIGHTNESS)
        bl_eff = custom_get(fd, CH_RGB_MATRIX, VAL_BL_EFFECT)
        bl_spd = custom_get(fd, CH_RGB_MATRIX, VAL_BL_SPEED)
        bl_col = custom_get(fd, CH_RGB_MATRIX, VAL_BL_COLOR)
        lb_bri = custom_get(fd, CH_CUSTOM, VAL_LB_BRIGHTNESS)
        lb_eff = custom_get(fd, CH_CUSTOM, VAL_LB_EFFECT)
        lb_spd = custom_get(fd, CH_CUSTOM, VAL_LB_SPEED)
        lb_col = custom_get(fd, CH_CUSTOM, VAL_LB_COLOR)
        sleep_to = custom_get(fd, CH_CUSTOM, VAL_SLEEP_TIMEOUT)
        low_lat = custom_get(fd, CH_CUSTOM, VAL_LOW_LATENCY)
        ind_leds = custom_get(fd, CH_CUSTOM, VAL_INDICATOR_LEDS)
        bat_stat = custom_get(fd, CH_CUSTOM, VAL_BATTERY_STATUS)

        if any(x is None for x in (bl_bri, bl_eff, bl_spd, bl_col, lb_bri, lb_eff, lb_spd, lb_col, sleep_to, low_lat, ind_leds)):
            return {"connected": False, "error": "timeout"}

        battery = None
        if bat_stat is not None and len(bat_stat) >= 3:
            battery = {
                "percent": min(100, bat_stat[0]),
                "charging": bat_stat[1] != 0,
                "full": bat_stat[2] != 0,
            }

        return {
            "connected": True,
            "transport": transport,
            "hidBpfMissing": (transport == "2.4G") and check_2g4_hid_bpf_missing(),
            "battery": battery,
            "backlight": {
                "brightness": bl_bri[0],
                "effect": bl_eff[0],
                "speed": bl_spd[0],
                "hue": bl_col[0],
                "sat": bl_col[1],
            },
            "lightbar": {
                "brightness": lb_bri[0],
                "effect": lb_eff[0],
                "speed": lb_spd[0],
                "hue": lb_col[0],
                "sat": lb_col[1],
            },
            "sleepTimeout": sleep_to[0],
            "lowLatency": low_lat[0] != 0,
            "indicatorLeds": ind_leds[0] != 0,
        }
    except OSError as exc:
        return {"connected": False, "error": str(exc)}
    finally:
        os.close(fd)


def cmd_set(args):
    if len(args) < 2:
        return {"ok": False, "error": "usage"}

    save = False
    clean_args = []
    for a in args:
        if a == "--save":
            save = True
        else:
            clean_args.append(a)

    if len(clean_args) < 2:
        return {"ok": False, "error": "usage"}

    key = clean_args[0]
    vals = clean_args[1:]

    fd, transport, err = open_active_device()
    if fd is None:
        return {"ok": False, "connected": False, "error": err or "disconnected"}

    try:
        if key == "bl_brightness":
            ok = custom_set(fd, CH_RGB_MATRIX, VAL_BL_BRIGHTNESS, [clamp(vals[0], 0, 255)], save=save)
        elif key == "bl_effect":
            ok = custom_set(fd, CH_RGB_MATRIX, VAL_BL_EFFECT, [clamp(vals[0], 0, 44)], save=save)
        elif key == "bl_speed":
            ok = custom_set(fd, CH_RGB_MATRIX, VAL_BL_SPEED, [clamp(vals[0], 0, 255)], save=save)
        elif key == "bl_color":
            if len(vals) < 2:
                return {"ok": False, "error": "usage"}
            ok = custom_set(
                fd,
                CH_RGB_MATRIX,
                VAL_BL_COLOR,
                [clamp(vals[0], 0, 255), clamp(vals[1], 0, 255)],
                save=save,
            )
        elif key == "lb_brightness":
            ok = custom_set(fd, CH_CUSTOM, VAL_LB_BRIGHTNESS, [clamp(vals[0], 0, 255)], save=save)
        elif key == "lb_effect":
            ok = custom_set(fd, CH_CUSTOM, VAL_LB_EFFECT, [clamp(vals[0], 0, 7)], save=save)
        elif key == "lb_speed":
            ok = custom_set(fd, CH_CUSTOM, VAL_LB_SPEED, [clamp(vals[0], 0, 255)], save=save)
        elif key == "lb_color":
            if len(vals) < 2:
                return {"ok": False, "error": "usage"}
            ok = custom_set(
                fd,
                CH_CUSTOM,
                VAL_LB_COLOR,
                [clamp(vals[0], 0, 255), clamp(vals[1], 0, 255)],
                save=save,
            )
        elif key == "sleep_timeout":
            ok = custom_set(fd, CH_CUSTOM, VAL_SLEEP_TIMEOUT, [clamp(vals[0], 0, 7)], save=save)
        elif key == "low_latency":
            ok = custom_set(fd, CH_CUSTOM, VAL_LOW_LATENCY, [1 if int(vals[0]) else 0], save=save)
        elif key == "indicator_leds":
            ok = custom_set(fd, CH_CUSTOM, VAL_INDICATOR_LEDS, [1 if int(vals[0]) else 0], save=save)
        else:
            return {"ok": False, "error": f"unknown key: {key}"}

        return {"ok": ok, "connected": True, "transport": transport}
    except (OSError, ValueError) as exc:
        return {"ok": False, "connected": False, "error": str(exc)}
    finally:
        os.close(fd)


def main():
    if len(sys.argv) < 2:
        print(json.dumps({"ok": False, "error": "missing command"}))
        return 1

    action = sys.argv[1]
    if action == "get":
        res = cmd_get()
    elif action == "set":
        res = cmd_set(sys.argv[2:])
    else:
        res = {"ok": False, "error": f"unknown action: {action}"}

    print(json.dumps(res, separators=(",", ":")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
