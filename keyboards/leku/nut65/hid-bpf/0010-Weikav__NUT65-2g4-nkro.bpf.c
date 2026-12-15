// SPDX-License-Identifier: GPL-2.0-only
/*
 * HID-BPF fixup for the Weikav / LEKU NUT65 2.4G wireless dongle (342D:E51A).
 *
 * The dongle exposes a dedicated 120-bit NKRO keyboard interface (43-byte
 * report descriptor) alongside its 6KRO boot keyboard interface, but its
 * firmware mistakenly tags the 120 x 1-bit input field as Input (Data, Array)
 * (0x81 0x00) instead of Input (Data, Variable) (0x81 0x02), and sets
 * Usage Maximum to 0x7C (125 usages) for a 120-bit report.
 *
 * Linux's hid-input strictly treats a 1-bit Array item as index 0/1
 * (NoEvent / ErrorRollOver), causing all keys beyond 6KRO in 2.4G mode to be
 * dropped. Flipping 0x81 0x00 -> 0x81 0x02 (and clamping Usage Maximum to
 * 0x77 to match Report Count 120) enables full 2.4G NKRO on Linux.
 */

#include "vmlinux.h"
#include "hid_bpf.h"
#include "hid_bpf_helpers.h"
#include <bpf/bpf_tracing.h>

#define VID_LEKU       0x342D
#define PID_NUT65      0xE51A
#define NKRO_RDESC_LEN 43

HID_BPF_CONFIG(
    HID_DEVICE(BUS_USB, HID_GROUP_GENERIC, VID_LEKU, PID_NUT65)
);

static __always_inline bool is_nut65_2g4_nkro_rdesc(const __u8 *rdesc, __u32 size)
{
    if (size != NKRO_RDESC_LEN)
        return false;

    /* Match the exact 2.4G dongle NKRO descriptor fragment:
     *   05 07        Usage Page (Keyboard/Keypad)
     *   19 00        Usage Minimum (0x00)
     *   29 7c        Usage Maximum (0x7c)
     *   15 00 25 01  Logical Minimum (0), Logical Maximum (1)
     *   95 78 75 01  Report Count (120), Report Size (1)
     *   81 00        Input (Data, Array, Abs)  <-- buggy tag
     */
    return rdesc[6]  == 0x05 && rdesc[7]  == 0x07 &&
           rdesc[8]  == 0x19 && rdesc[9]  == 0x00 &&
           rdesc[10] == 0x29 && rdesc[11] == 0x7c &&
           rdesc[16] == 0x95 && rdesc[17] == 0x78 &&
           rdesc[18] == 0x75 && rdesc[19] == 0x01 &&
           rdesc[20] == 0x81 && rdesc[21] == 0x00;
}

SEC("syscall")
int probe(struct hid_bpf_probe_args *ctx)
{
    /* Only attach to the 2.4G dongle's buggy NKRO interface; ignore the 6KRO,
     * VIA Raw HID, and USB wired interfaces that share 342D:E51A. */
    if (!is_nut65_2g4_nkro_rdesc(ctx->rdesc, ctx->rdesc_size))
        ctx->retval = -EINVAL;
    else
        ctx->retval = 0;

    return 0;
}

SEC("struct_ops/hid_rdesc_fixup")
int BPF_PROG(nut65_2g4_nkro_rdesc_fixup, struct hid_bpf_ctx *hctx)
{
    __u8 *data = hid_bpf_get_data(hctx, 0 /* offset */, 4096 /* size */);
    if (!data)
        return 0; /* EPERM */

    if (is_nut65_2g4_nkro_rdesc(data, hctx->size)) {
        data[11] = 0x77; /* Usage Maximum (0x77 -> 120 usages matching Report Count 0x78) */
        data[21] = 0x02; /* Input (Data, Variable, Absolute) */
    }

    return 0;
}

SEC(".struct_ops.link")
struct hid_bpf_ops nut65_2g4_nkro = {
    .hid_rdesc_fixup = (void *)nut65_2g4_nkro_rdesc_fixup,
};

char _license[] SEC("license") = "GPL";
