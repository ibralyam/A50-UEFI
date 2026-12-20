/* Register offsets used by stage0.  EVERY entry cites the Samsung kernel source of YOUR phone's
 * family (dpu20/cal_9610, the zip you sent).  Bases come from your live DT / dmesg.
 * stage0 only READS these, except under -DDECON_TRIGGER=1 (see main.c). */
#ifndef A50_SFR_H
#define A50_SFR_H

/* bases: device.conf [VERIFIED] (DT + /proc/iomem) */
#define DECON_F_BASE   0x148b0000ull
/* IDMA ("dma res" per DPP, dmesg): dpp0..3 */
#define IDMA0_BASE     0x14884000ull
#define IDMA1_BASE     0x14883000ull
#define IDMA2_BASE     0x14881000ull
#define IDMA3_BASE     0x14882000ull

/* cal_9610/regs-decon.h */
#define DECON_GLOBAL_CONTROL        0x0000u  /* bit4 RUN_STATUS, bit5 IDLE_STATUS, bit8 CMD mode */
#define DECON_SHADOW_REG_UPDATE_REQ 0x0060u  /* bit31 GLOBAL */
#define DECON_HW_SW_TRIG_CONTROL    0x0070u  /* bit0 HW_TRIG_EN, bit4 HW_TRIG_MASK_DECON, bit8 SW_TRIG_EN */
#define DECON_HW_TE_CNT             0x0078u
#define DECON_WIN_CONTROL_0(w)      (0x1000u + (w) * 0x30u)
#define DECON_DATA_PATH_CONTROL_0   0x0214u  /* WIN_EN_F(w) = 1 << (4*w) */
#define DECON_DATA_PATH_CONTROL_1   0x0218u  /* WIN_CHMAP_F(w, ch) = ch << (4*w) */
#define DECON_DATA_PATH_CONTROL_2   0x0230u
#define DECON_CLOCK_CONTROL_0       0x00F0u
#define IDMA_IRQ                    0x0004u

#define DECON_RUN_STATUS            (1u << 4)
#define DECON_UPDATE_GLOBAL         (1u << 31)
#define DECON_HW_TRIG_EN            (1u << 0)
#define DECON_HW_TRIG_MASK          (1u << 4)

/* cal_9610/regs-dpp.h (IDMA block) */
#define IDMA_ENABLE                 0x0000u
#define IDMA_SRC_SIZE               0x0010u
#define IDMA_IN_BASE_ADDR_Y         0x0040u

#endif
