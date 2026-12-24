// SPDX-License-Identifier: GPL-2.0
/*
 * p104x8 — ступенчатое получение Gen2 x8 на P104-100 через root port.
 *
 * Всё делается в ядре (никакого /dev/mem): BAR0 через ioremap ресурса PCI,
 * LNKCTL/LNKCAP/LNKSTA — через pcie_capability_*.
 *
 * Ступени (через sysfs /sys/kernel/p104x8/action):
 *   declare     — подготовить ARM-регистры и объявить ширину x8 в 0x8C040
 *   retrain     — Retrain Link на root port (bit5), без SBR/remove/FLR
 *   linkdisable — Link Disable (bit4) assert/release: LTSSM делает Detect
 *   read        — только чтение LNKCAP/LNKSTA/0x8C040/0x8C080
 *
 * Сначала выполняются только declare+read (декларация без обрыва линка),
 * затем отдельно решается вопрос о retrain/linkdisable.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/pci.h>
#include <linux/ioport.h>
#include <linux/io.h>
#include <linux/delay.h>
#include <linux/sysfs.h>
#include <linux/err.h>

#define OFF_LINKCFG0 0x8C040
#define OFF_LINKWID  0x8C080
#define OFF_CONFIG   0x8841C
#define OFF_LTSSM    0x8872C
#define OFF_AUX      0x8B980
#define OFF_GASKET   0x88150
#define OFF_GASKET2  0x8814C
#define OFF_TLS      0x880A8
#define OFF_VSEC     0x88610
#define OFF_CAP2     0x880A4
#define OFF_CYA      0x8C2C0
#define BAR0_MAP_LEN 0x90000

/* Целевые значения PR5 (x16-вариант). Для x8 WIDTH-биты = bit30, не bit31. */
#define PR5_CONFIG_BIT11 0x00000800u
/* PR5 «до/после»: 0x8841C 0xC0B40500 -> 0xC0B40D00.
 * Серверный gen2kr держит 0xC0B4AD00 — лишние bit13|bit15 (0xA000).
 * Здесь пишем ровно значение PR5 (с read-back). */
#define PR5_CONFIG_FULL 0xC0B40D00u
#define PR5_LTSSM_TARGET 0x00000006u
#define PR5_AUX_TARGET   0x0200A043u
#define PR5_GASKET_OR    0x00000180u
#define PR5_LINKWID_X8   0x00000808u
/* Полный набор PR5 (эталон wle_log.txt, ПК x16 — для x8 те же значения,
 * кроме WIDTH-битов в 0x8C040 и зеркала 0x8C080). */
#define PR5_GASKET_FULL  0xE0000195u  /* 0x88150 */
#define PR5_GASKET2_FULL 0x0B00001Bu  /* 0x8814C, bit26 должен быть 0 */
#define PR5_TLS_FULL     0x00000001u  /* 0x880A8 */
/* 0x8C040: WIDTH[31:29], SPEED[19:18], COMMIT bit22.
 * x8 => WIDTH=010 => бит30. arm с COMMIT(bit22) = 0x40000000|0x00400000|0x89000
 * = 0x40489000. ПК-эталон для x16: 0x80089000 (bit31 + bit22).
 * ВАЖНО: младшее поле заменяем ЦЕЛИКОМ, OR запрещён
 * (SPEED[19:18]=0b11 => link down + падение карты, доказано 21.12). */
#define LINKCFG_ARM_X8    0x40489000u
#define LINKCFG_PRE_X8    0x404CD800u
#define LINKCFG_GEN2_X8   0x40445800u
#define LINKCFG_GEN2_CM   0x40445801u

static struct pci_dev *g_gpu;
static struct pci_dev *g_root;
static void __iomem *g_bar;
static u16 g_saved_lnkctl;

static void dump_state(const char *tag);
static int do_declare(void);
static int do_epinit(void);

/* PC-project (gen2kr.c) style unlock: adds the VSEC / DIS_G2 writes to the
 * width recipe.  Enabled per-run by the "p2width8_pck" command. */
static int g_pck_style;

/* Apply arm_write() (0x8841C bit11, 0x8872C=6, 0x8B980, 0x88150|0x180)
 * inside do_p2width_ex(), BEFORE the SBR.  Enabled per-run by the
 * "p2width8_arm" command.  The working x8 Gen2 recipe is unchanged. */
static int g_use_arm;

static void dump_state(const char *tag)
{
	u32 v;
	u16 lnkcap = 0, lnksta = 0, lnkctl = 0, lnkctl2 = 0;
	int cap_ep = 0, cap_root = 0;

	if (g_gpu) {
		cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
		if (cap_ep) {
			pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCAP, &lnkcap);
			pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKSTA, &lnksta);
			pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL, &lnkctl);
			pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL2, &lnkctl2);
		}
	}
	if (g_root) {
		cap_root = pci_find_capability(g_root, PCI_CAP_ID_EXP);
		if (cap_root) {
			u16 rc = 0, rs = 0;
			pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCAP, &rc);
			pci_read_config_word(g_root, cap_root + PCI_EXP_LNKSTA, &rs);
			pr_info("p104x8[%s]: ROOT %02x:%02x.%x cap=%x LNKCAP=%04x LNKSTA=%04x\n",
				tag, g_root->bus->number, g_root->devfn >> 3,
				g_root->devfn & 7, cap_root, rc, rs);
		}
	}
	if (g_bar) {
		v = readl(g_bar + OFF_LINKCFG0);
		pr_info("p104x8[%s]: GPU BAR0 0x8C040=%08x 0x8C080=%08x 0x8841C=%08x 0x8872C=%08x 0x8B980=%08x 0x88150=%08x\n",
			tag, v, readl(g_bar + OFF_LINKWID), readl(g_bar + OFF_CONFIG),
			readl(g_bar + OFF_LTSSM), readl(g_bar + OFF_AUX), readl(g_bar + OFF_GASKET));
	}
	if (cap_ep)
		pr_info("p104x8[%s]: EP   cap=%x LNKCAP=%04x (max speed=%u width=x%u) LNKSTA=%04x (cur speed=%u width=x%u) LNKCTL=%04x LNKCTL2=%04x\n",
			tag, cap_ep, lnkcap,
			(lnkcap & 0x0f), ((lnkcap >> 4) & 0x3f),
			lnksta, (lnksta & 0x0f), ((lnksta >> 4) & 0x3f),
			lnkctl, lnkctl2);
}

/* Ждём, пока BAR0 начнёт отвечать (на холодной загрузке GPU может быть в D3). */
static int wait_bar0_alive(void)
{
	int i;
	u32 v;

	for (i = 0; i < 100; i++) {
		v = readl(g_bar + OFF_LINKCFG0);
		if (v != 0xFFFFFFFFu)
			return 0;
		pci_set_power_state(g_gpu, PCI_D0);
		pci_enable_device(g_gpu);
		msleep(50);
	}
	return -ETIMEDOUT;
}

/* Запись ARM-регистров PR5 с read-back — только для холодного старта,
 * когда биты ещё не взведены. Прочие биты не трогаем: gen2kr держит
 * в 0x8841C свои (0x8d00 -> 0xad00). */
static int arm_write(void)
{
	u32 v, nv;

	/* 1. 0x8841C: взвести bit11 (в PR5 для x16 это 0xC0B40D00) */
	v = readl(g_bar + OFF_CONFIG);
	nv = v | PR5_CONFIG_BIT11;
	writel(nv, g_bar + OFF_CONFIG);
	msleep(20);
	if (readl(g_bar + OFF_CONFIG) != nv) {
		pr_err("p104x8: 0x8841C readback mismatch: wrote %08x got %08x\n",
			nv, readl(g_bar + OFF_CONFIG));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8841C %08x -> %08x (PR5 bit11)\n", v, nv);

	/* 2. 0x8872C (XVE_OVR) = 6 */
	v = readl(g_bar + OFF_LTSSM);
	writel(PR5_LTSSM_TARGET, g_bar + OFF_LTSSM);
	msleep(20);
	if (readl(g_bar + OFF_LTSSM) != PR5_LTSSM_TARGET) {
		pr_err("p104x8: 0x8872C readback mismatch: got %08x\n",
			readl(g_bar + OFF_LTSSM));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8872C %08x -> %08x\n", v, PR5_LTSSM_TARGET);

	/* 3. 0x8B980 (AUX) = 0x0200A043 */
	v = readl(g_bar + OFF_AUX);
	writel(PR5_AUX_TARGET, g_bar + OFF_AUX);
	msleep(20);
	if (readl(g_bar + OFF_AUX) != PR5_AUX_TARGET) {
		pr_err("p104x8: 0x8B980 readback mismatch: got %08x\n",
			readl(g_bar + OFF_AUX));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8B980 %08x -> %08x\n", v, PR5_AUX_TARGET);

	/* 4. 0x88150 (GASKET) |= 0x180 */
	v = readl(g_bar + OFF_GASKET);
	nv = v | PR5_GASKET_OR;
	if (nv != v)
		writel(nv, g_bar + OFF_GASKET);
	msleep(20);
	if ((readl(g_bar + OFF_GASKET) & PR5_GASKET_OR) != PR5_GASKET_OR) {
		pr_err("p104x8: 0x88150 readback mismatch: got %08x\n",
			readl(g_bar + OFF_GASKET));
		return -EINVAL;
	}
	pr_info("p104x8: 0x88150 %08x -> %08x (|0x180)\n", v, nv);

	return 0;
}

/* Холодный старт: ARM-регистры + декларация ширины x8. */
static int do_predeclare(void)
{
	int rc;

	if (!g_bar)
		return -ENODEV;

	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает (ffffffff), abort\n");
		return rc;
	}
	pr_info("p104x8: BAR0 жив, исходное состояние:\n");
	dump_state("predeclare-before");

	rc = arm_write();
	if (rc)
		return rc;
	rc = do_declare();
	if (rc)
		return rc;

	dump_state("predeclare");
	return 0;
}

/* Дамп extended config space root-портов: 0x504 (target width bits17:16)
 * и 0xD0C — из PR5-лога ПК. Сравниваем наш 00:02.0 (обучает x4)
 * с рабочим портом 80:02.2 (там GTX 1080 сел на x8). */
static void do_dump3(void)
{
	struct pci_dev *d;
	u32 v;
	int cap;
	u16 lc;
	int b, s, f;

	for (b = 0; b < 2; b++) {
		for (s = 0; s < 32; s++) {
			for (f = 0; f < 8; f++) {
				d = pci_get_domain_bus_and_slot(0, b ? 0x80 : 0x00,
						PCI_DEVFN(s, f));
				if (!d || pci_is_bridge(d))
					continue;
				cap = pci_find_capability(d, PCI_CAP_ID_EXP);
				if (!cap)
					continue;
				pci_read_config_word(d, cap + PCI_EXP_LNKCAP, &lc);
				v = 0xffffffffu;
				pci_read_config_dword(d, 0x504, &v);
				pr_info("p104x8[dump3]: ROOT %02x:%02x.%u LNKCAP=%04x (maxwidth=%u) cfg504=%08x (bits17:16=%u)\n",
					d->bus->number, d->dev, PCI_FUNC(d->devfn),
					lc, (lc >> 4) & 0x3f, v, (v >> 16) & 3);
			}
		}
	}
	dump_state("dump3");
}

/* Дамп неизвестных из PR5-лога регистров: GPU BAR0 0x504/0xD0C (target width)
 * и extended config space root-порта (0x100..0x2FF) — там в ПК-рецепте
 * было "0x504 = 0x00030000 bits17:16=3" (target width) и "0xD0C = 0". */
static void do_dump2(void)
{
	u32 v;
	int i, cap;

	pr_info("p104x8[dump2]: GPU BAR0 0x504=%08x 0xD0C=%08x 0x8C040=%08x 0x8C080=%08x 0x8C2C0=%08x\n",
		readl(g_bar + 0x504), readl(g_bar + 0xD0C),
		readl(g_bar + OFF_LINKCFG0), readl(g_bar + OFF_LINKWID),
		readl(g_bar + 0x8C2C0));
	for (i = 0x504; i <= 0x530; i += 4)
		pr_info("p104x8[dump2]: GPU BAR0 +0x%03x = %08x\n", i, readl(g_bar + i));

	if (g_root) {
		cap = pci_find_capability(g_root, PCI_CAP_ID_EXP);
		pr_info("p104x8[dump2]: root exp cap = %x\n", cap);
		for (i = 0x100; i <= 0x300; i += 4) {
			v = 0xffffffffu;
			pci_read_config_dword(g_root, i, &v);
			if (v != 0x00000000u && v != 0xffffffffu)
				pr_info("p104x8[dump2]: root cfg 0x%03x = %08x\n", i, v);
		}
	}
	dump_state("dump2");
}

/* Подъём GPU в D0 и проверка, что BAR0 отвечает (cold boot, без драйвера). */
static int do_poweron(void)
{
	int rc;

	rc = pci_set_power_state(g_gpu, PCI_D0);
	pr_info("p104x8: pci_set_power_state(D0) rc=%d\n", rc);
	pci_enable_device(g_gpu);
	msleep(100);
	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает после D0 (rc=%d) — GPU не поднялся без драйвера\n", rc);
		dump_state("poweron");
		return rc;
	}
	pr_info("p104x8: BAR0 жив после D0\n");
	dump_state("poweron");
	return 0;
}

static int do_pr5full(void)
{
	u32 v, nv;

	if (!g_bar)
		return -ENODEV;

	v = readl(g_bar + OFF_CONFIG);
	nv = PR5_CONFIG_FULL;
	pr_info("p104x8: 0x8841C %08x -> %08x (PR5 exact, x16-паттерн)\n", v, nv);
	writel(nv, g_bar + OFF_CONFIG);
	msleep(30);
	v = readl(g_bar + OFF_CONFIG);
	if (v != nv) {
		pr_err("p104x8: 0x8841C readback mismatch: wrote %08x got %08x\n", nv, v);
		return -EINVAL;
	}
	pr_info("p104x8: 0x8841C = %08x принят\n", v);
	dump_state("pr5full");
	return 0;
}

static int do_declare(void)
{
	u32 v, nv;
	u32 wid, w2;
	u32 capm, c2;

	if (!g_bar)
		return -ENODEV;

	/* 1. ARM-подготовка по PR5 — проверяем read-only, что нужные биты
	 *    уже взведены (0x8841C bit11, 0x88150|0x180, 0x8B980, 0x8872C=6).
	 *    Лишних записей не делаем: 0x8841C целиком переписывать нельзя —
	 *    на этой машине gen2kr держит в нём свои биты (0x8d00 -> 0xad00). */
	v = readl(g_bar + OFF_CONFIG);
	if (!(v & (1u << 11))) {
		pr_err("p104x8: 0x8841C=%08x нет bit11, abort\n", v);
		return -EINVAL;
	}
	v = readl(g_bar + OFF_GASKET);
	if ((v & 0x180u) != 0x180u) {
		pr_err("p104x8: 0x88150=%08x нет 0x180, abort\n", v);
		return -EINVAL;
	}
	v = readl(g_bar + OFF_AUX);
	if (v != 0x0200A043u) {
		pr_err("p104x8: 0x8B980=%08x != 0200A043, abort\n", v);
		return -EINVAL;
	}
	v = readl(g_bar + OFF_LTSSM);
	if (v != 0x00000006u) {
		pr_err("p104x8: 0x8872C=%08x != 6, abort\n", v);
		return -EINVAL;
	}
	pr_info("p104x8: ARM-регистры уже взведены (0x8841C=%08x 0x88150=%08x 0x8B980=%08x 0x8872C=%08x)\n",
		readl(g_bar + OFF_CONFIG), readl(g_bar + OFF_GASKET),
		readl(g_bar + OFF_AUX), readl(g_bar + OFF_LTSSM));

	/* 2. Декларация ширины x8: поле WIDTH[31:29] = 0b010 (bit30),
	 *    SPEED[19:18] = 1 (Gen2), COMMIT (bit0) НЕ выставляем.
	 *    PR5: аналог для x16 = 0x80545800 => для x8 = 0x40045800. */
	v = readl(g_bar + OFF_LINKCFG0);
	if (v == 0xFFFFFFFFu || (v & 1u)) {
		pr_err("p104x8: 0x8C040=%08x недоверенный (ffffffff/COMMIT=1), abort\n", v);
		return -EINVAL;
	}
	nv = (v & ~0xF8000000u) | 0x40000000u | 0x00045800u;
	writel(nv, g_bar + OFF_LINKCFG0);
	msleep(30);
	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: 0x8C040 -> %08x (readback %08x) width=x8 Gen2 declared\n", nv, v);
	if (v != nv) {
		pr_err("p104x8: 0x8C040 readback mismatch, abort\n");
		return -EINVAL;
	}

	/* 2b. LINK_WIDTH mirror 0x8C080: x4=0x0404, x16=0x1010 => x8=0x0808.
	 * Пишем и проверяем readback; если не принято — возвращаем как было. */
	wid = readl(g_bar + OFF_LINKWID);
	pr_info("p104x8: 0x8C080 before = %08x\n", wid);
	writel(0x00000808u, g_bar + OFF_LINKWID);
	msleep(20);
	w2 = readl(g_bar + OFF_LINKWID);
	if (w2 != 0x00000808u) {
		pr_err("p104x8: 0x8C080 не принял 0x0808 (readback %08x), откат\n", w2);
		writel(wid, g_bar + OFF_LINKWID);
	} else {
		pr_info("p104x8: 0x8C080 = %08x (LINK_WIDTH x8)\n", w2);
	}

	dump_state("declare");
	return 0;
}

/* LnkCtl2: target link speed.
 * По PCIe spec биты [3:1] = Supported Link Speeds Vector (target speed):
 *   0b001 = 2.5 GT/s, 0b110 = 5 GT/s (2.5+5).
 * ПК-рецепт писал 0x0022 (bit1 + bit5 de-emph) — на ПК это дало Gen2.
 * Здесь пробуем оба и оставляем тот, который железо приняло.
 * Root-порт: LnkCtl2@0xC0 = 0x0002 (Target 5GT/s уже в target?), читаем. */
static int do_lnkctl2(void)
{
	u16 v = 0, rb = 0;
	int cap_ep, cap_root;

	if (!g_gpu || !g_root)
		return -ENODEV;
	cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
	cap_root = pci_find_capability(g_root, PCI_CAP_ID_EXP);
	if (!cap_ep || !cap_root)
		return -ENODEV;

	/* --- EP: TLS = 2 (5 GT/s). Формула из рабочего рецепта:
	 *     (cur & ~0xF) | 2   — младшие 4 бита LNKCTL2 = target speed. */
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL2, &v);
	pr_info("p104x8: EP LnkCtl2 %04x -> TLS=2 (5GT/s)\n", v);
	pci_write_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL2,
			      (u16)((v & ~0x000Fu) | 0x0002u));
	msleep(20);
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL2, &rb);
	pr_info("p104x8: EP LnkCtl2 readback %04x (target %04x)\n", rb,
		(u16)((v & ~0x000Fu) | 0x0002u));

	/* --- Root: то же + retrain (LNKCTL bit5) --- */
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL2, &v);
	pr_info("p104x8: RP LnkCtl2 %04x -> TLS=2 (5GT/s)\n", v);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL2,
			      (u16)((v & ~0x000Fu) | 0x0002u));
	msleep(20);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL2, &rb);
	pr_info("p104x8: RP LnkCtl2 readback %04x (target %04x)\n", rb,
		(u16)((v & ~0x000Fu) | 0x0002u));

	/* --- Retrain Link на root-порту (LNKCTL bit5) --- */
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &v);
	pr_info("p104x8: RP LNKCTL %04x -> retrain\n", v);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL, (u16)(v | 0x0020u));
	msleep(100);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rb);
	pr_info("p104x8: RP LNKCTL readback %04x\n", rb);
	msleep(200);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rb);
	pr_info("p104x8: RP LNKCTL settled %04x\n", rb);

	msleep(500);
	dump_state("lnkctl2");
	return 0;
}

/* Полный сценарий x8 по образцу рабочего ПК-рецепта (wle_log.txt):
 *  1) ARM-регистры PR5 (0x8841C, 0x8872C, 0x8B980, 0x88150)
 *  2) 0x8C040 двумя шагами: pre-arm 0x400CD800 -> arm 0x40089000
 *     (ширина x8, WIDTH[31:29]=010; speed-коммит НЕ ставим)
 *  3) 0x8C080 = 0x00000808 (mirror ширины x8)
 *  4) EP LnkCtl2 = 0x0022, RP LnkCtl2 = 0x0042 (target 5GT/s)
 *  5) пауза -> чтение LnkSta (negotiated speed/width)
 */
/* Сценарий x8 v2: ARM + точная двухшаговая запись 0x8C040 + retrain.
 *
 * Константы — из рабочего ПК-рецепта (wle_log.txt), с x16->x8:
 *   PC x16: pre-arm 0x800CD800 -> arm 0x80089000 -> (Link Disable)
 *           -> Gen2 0x80045800 + EP LnkCtl2 0x0022 + RP LnkCtl2 0x0042
 *   Наш x8: pre-arm 0x400CD800 -> arm 0x40089000
 *           -> (Retrain Link, bit5 в root LNKCTL)
 *           -> Gen2 0x40445800 + LnkCtl2
 *
 * ВАЖНО: значения пишем ТОЧНО (без OR по младшим битам) — младшее поле
 * 0x8C040 меняется целиком: 0x89000 (arm) и 0x45800 (Gen2) — разные
 * наборы битов, их нельзя смешивать (SPEED[19:18] = 0b11 -> link down).
 */
/* Полный набор PR5 — ТОЧНЫЕ значения (эталон wle_log.txt).
 * Отличие от arm_write(): пишем ровно целевые значения, а не OR-маски.
 *   0x8841C = 0xC0B40D00 (gen2kr держит 0xC0B4AD00 — лишние 0xA000)
 *   0x8872C = 0x00000006
 *   0x8B980 = 0x0200A043
 *   0x88150 = 0xE0000195
 *   0x8814C = 0x0B00001B (bit26 == 0 обязателен)
 *   0x880A8 = 0x00000001
 * Каждая запись — с read-back и abort при несовпадении. */
static int pr5exact(void)
{
	u32 v, nv;

	/* 1. 0x8841C = 0xC0B40D00 */
	v = readl(g_bar + OFF_CONFIG);
	writel(PR5_CONFIG_FULL, g_bar + OFF_CONFIG);
	msleep(20);
	if (readl(g_bar + OFF_CONFIG) != PR5_CONFIG_FULL) {
		pr_err("p104x8: 0x8841C mismatch: wrote %08x got %08x\n",
			PR5_CONFIG_FULL, readl(g_bar + OFF_CONFIG));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8841C %08x -> %08x (PR5 exact)\n", v, PR5_CONFIG_FULL);

	/* 2. 0x8872C = 6 */
	v = readl(g_bar + OFF_LTSSM);
	writel(PR5_LTSSM_TARGET, g_bar + OFF_LTSSM);
	msleep(20);
	if (readl(g_bar + OFF_LTSSM) != PR5_LTSSM_TARGET) {
		pr_err("p104x8: 0x8872C mismatch: got %08x\n",
			readl(g_bar + OFF_LTSSM));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8872C %08x -> %08x\n", v, PR5_LTSSM_TARGET);

	/* 3. 0x8B980 = 0x0200A043 */
	v = readl(g_bar + OFF_AUX);
	writel(PR5_AUX_TARGET, g_bar + OFF_AUX);
	msleep(20);
	if (readl(g_bar + OFF_AUX) != PR5_AUX_TARGET) {
		pr_err("p104x8: 0x8B980 mismatch: got %08x\n",
			readl(g_bar + OFF_AUX));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8B980 %08x -> %08x\n", v, PR5_AUX_TARGET);

	/* 4. 0x88150 = 0xE0000195 (точно, не |0x180) */
	v = readl(g_bar + OFF_GASKET);
	writel(PR5_GASKET_FULL, g_bar + OFF_GASKET);
	msleep(20);
	if (readl(g_bar + OFF_GASKET) != PR5_GASKET_FULL) {
		pr_err("p104x8: 0x88150 mismatch: got %08x\n",
			readl(g_bar + OFF_GASKET));
		return -EINVAL;
	}
	pr_info("p104x8: 0x88150 %08x -> %08x (bits7+8 set)\n", v, PR5_GASKET_FULL);

	/* 5. 0x8814C = 0x0B00001B (bit26 должен быть 0) */
	v = readl(g_bar + OFF_GASKET2);
	writel(PR5_GASKET2_FULL, g_bar + OFF_GASKET2);
	msleep(20);
	if (readl(g_bar + OFF_GASKET2) != PR5_GASKET2_FULL) {
		pr_err("p104x8: 0x8814C mismatch: got %08x\n",
			readl(g_bar + OFF_GASKET2));
		return -EINVAL;
	}
	pr_info("p104x8: 0x8814C %08x -> %08x (bit26=0)\n", v, PR5_GASKET2_FULL);

	/* 6. 0x880A8 = 0x00000001 (TLS/width-switch enable) */
	v = readl(g_bar + OFF_TLS);
	writel(PR5_TLS_FULL, g_bar + OFF_TLS);
	msleep(20);
	if (readl(g_bar + OFF_TLS) != PR5_TLS_FULL) {
		pr_err("p104x8: 0x880A8 mismatch: got %08x\n",
			readl(g_bar + OFF_TLS));
		return -EINVAL;
	}
	pr_info("p104x8: 0x880A8 %08x -> %08x\n", v, PR5_TLS_FULL);

	return 0;
}

/* Полный PR5 + arm с COMMIT(bit22) — как в эталоне ПК (0x80089000 для x16).
 * Для x8: WIDTH[31:29]=010 => 0x40000000, COMMIT bit22 => 0x00400000,
 * младшее поле 0x89000 => 0x40489000.
 * Далее Link Disable должен дать x8, и только потом Gen2. */
static int do_pr5exact(void)
{
	u32 v;
	int rc;

	if (!g_bar)
		return -ENODEV;

	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает (ffffffff), abort\n");
		return rc;
	}

	dump_state("pr5exact-before");

	rc = pr5exact();
	if (rc)
		return rc;

	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: 0x8C040 baseline %08x\n", v);

	/* pre-arm: WIDTH=x8 + COMMIT, speed=Gen1 (0b00) + lower field 0xCD800 */
	writel(LINKCFG_PRE_X8, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 pre-arm -> %08x (readback %08x)\n",
		LINKCFG_PRE_X8, readl(g_bar + OFF_LINKCFG0));

	/* arm: WIDTH=x8 + COMMIT + 0x89000 (без speed-битов) */
	writel(LINKCFG_ARM_X8, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 arm -> %08x (readback %08x)\n",
		LINKCFG_ARM_X8, readl(g_bar + OFF_LINKCFG0));

	/* зеркало ширины x8 */
	v = readl(g_bar + OFF_LINKWID);
	writel(PR5_LINKWID_X8, g_bar + OFF_LINKWID);
	msleep(20);
	pr_info("p104x8: 0x8C080 %08x -> %08x (readback %08x)\n",
		v, PR5_LINKWID_X8, readl(g_bar + OFF_LINKWID));

	dump_state("pr5exact-armed");
	return 0;
}

/* Force the link down to x4 without touching the endpoint: the root port's
 * LNKCTL "Target Link Width" field (bits 23:22) = 3 (x4), then retrain.
 * Used as a fallback: if the RM refuses to init the card while it is at x8,
 * dropping the link to x4 brings RmInitAdapter back to life. */
static int do_x4down(void)
{
	u16 v, rb;
	int cap_root;

	if (!g_root)
		return -ENODEV;
	cap_root = pci_find_capability(g_root, PCI_CAP_ID_EXP);
	if (!cap_root)
		return -ENODEV;

	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &v);
	pr_info("p104x8: RP LNKCTL %04x -> target link width x4 (bits23:22=3)\n", v);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL,
			      (u16)((v & ~(0x3u << 22)) | (0x3u << 22)));
	msleep(20);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rb);
	pr_info("p104x8: RP LNKCTL readback %04x\n", rb);

	/* retrain */
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL, (u16)(rb | 0x0020u));
	msleep(100);
	msleep(300);
	msleep(500);
	dump_state("x4down");
	return 0;
}

static int do_x8arm(void)
{
	u32 v;
	int rc;

	if (!g_bar)
		return -ENODEV;

	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает, abort\n");
		return rc;
	}

	rc = arm_write();
	if (rc)
		return rc;

	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: 0x8C040 baseline %08x\n", v);

	writel(0x400CD800u, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 pre-arm -> 400cd800 (readback %08x)\n",
		readl(g_bar + OFF_LINKCFG0));

	writel(0x40089000u, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 arm -> 40089000 (readback %08x)\n",
		readl(g_bar + OFF_LINKCFG0));

	dump_state("x8arm");
	return 0;
}

static int do_x8full(void)
{
	u32 v, nv;
	int rc;

	if (!g_bar)
		return -ENODEV;

	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает, abort\n");
		return rc;
	}

	rc = arm_write();
	if (rc)
		return rc;

	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: 0x8C040 baseline %08x\n", v);
	writel(0x400CD800u, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 pre-arm readback %08x\n", readl(g_bar + OFF_LINKCFG0));

	writel(0x40089000u, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 arm readback %08x (width=x8)\n", readl(g_bar + OFF_LINKCFG0));

	v = readl(g_bar + OFF_LINKWID);
	pr_info("p104x8: 0x8C080 %08x -> 00000808 (mirror x8)\n", v);
	writel(0x00000808u, g_bar + OFF_LINKWID);
	msleep(20);
	pr_info("p104x8: 0x8C080 readback %08x\n", readl(g_bar + OFF_LINKWID));

	dump_state("x8full-arm");

	/* Speed-commit по x8-профилю p2unlock: пишем ТОЧНО 0x40445800
	 * (WIDTH[31:29]=010=x8, SPEED[19:18]=01=5GT/s, COMMIT bit22),
	 * затем commit-бит0 -> 0x40445801.
	 * Значение НЕ собираем OR-ом из текущего — младшее поле заменяем целиком. */
	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: 0x8C040 before speed-commit %08x\n", v);
	writel(0x40445800u, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 speed pre_commit -> 40445800 (readback %08x)\n",
		readl(g_bar + OFF_LINKCFG0));

	writel(0x40445801u, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 commit -> 40445801 (readback %08x)\n",
		readl(g_bar + OFF_LINKCFG0));

	do_lnkctl2();

	msleep(1000);
	dump_state("x8full-after");
	return 0;
}

/*
 * x8live: объявить endpoint'у ширину x8 (WIDTH[31:27]=2 => бит30) и
 * перетренировать линк БЕЗ разрыва (EP-side Retrain Link, LNKCTL bit5).
 *
 * Почему не Link Disable: на серверном Haswell-EP root-порту 00:02.0
 * pulse Link Disable рвёт карту с шины (Xid 79 "GPU has fallen off the bus"
 * + Xid 154, 21.12). На ПК (PEG upstream 00:01.0) тот же pulse работал.
 * EP-side retrain не разрывает линк - только перезапускает тренировку.
 *
 * Порядок:
 *   1) 0x8C040 arm = 0x40089000 (WIDTH=x8, COMMIT bit22)
 *      Ширина кодируется как lanes/4: WIDTH=1 => x4, 2 => x8, 4 => x16
 *      (эталон ПК: 0x80089000 => x16, LnkCap стал maxwidth=x16).
 *   2) 0x8C080 = 0x00000808 (mirror x8; запись может быть отвергнута)
 *   3) EP LnkCtl2 TLS = 2 (5 GT/s)
 *   4) EP LNKCTL |= 0x20 (Retrain Link) - мягкий рестарт тренировки
 *   5) если ширина не выросла - root LNKCTL |= 0x20 (root retrain)
 */
static int do_x8live(void)
{
	u32 v, nv;
	u16 lc = 0, sta = 0, lcap = 0;
	int rc, i, cap_ep, cap_root;

	if (!g_bar || !g_gpu)
		return -ENODEV;

	cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
	if (!cap_ep) {
		pr_err("p104x8: PCIe capability не найдена\n");
		return -ENODEV;
	}

	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает, abort\n");
		return rc;
	}

	dump_state("x8live-before");

	/* --- 1) arm ширины x8 ---------------------------------------- */
	v = readl(g_bar + OFF_LINKCFG0);
	nv = 0x40089000u;	/* WIDTH=x8 (bit30), COMMIT(bit22), speed bits */
	pr_info("p104x8: 0x8C040 arm x8: %08x -> %08x\n", v, nv);
	writel(nv, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 arm readback %08x\n", readl(g_bar + OFF_LINKCFG0));

	/* --- 2) mirror ширины ----------------------------------------- */
	v = readl(g_bar + OFF_LINKWID);
	pr_info("p104x8: 0x8C080 %08x -> 00000808 (mirror x8)\n", v);
	writel(0x00000808u, g_bar + OFF_LINKWID);
	msleep(20);
	pr_info("p104x8: 0x8C080 readback %08x\n", readl(g_bar + OFF_LINKWID));

	/* --- 3) EP LnkCtl2 TLS = 2 (5 GT/s) ---------------------------- */
	do_lnkctl2();

	/* --- 4) EP-side Retrain Link (мягкий) -------------------------- */
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL, &lc);
	pr_info("p104x8: EP LNKCTL %04x -> %04x (Retrain bit5)\n", lc, lc | 0x20);
	pci_write_config_word(g_gpu, cap_ep + PCI_EXP_LNKCTL, lc | 0x20);
	msleep(200);

	for (i = 0; i < 20; i++) {
		pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKSTA, &sta);
		pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCAP, &lcap);
		pr_info("p104x8: [x8live t%d] EP LNKSTA=%04x (speed=%u width=x%u) LNKCAP=%04x (max speed=%u width=x%u)\n",
			i * 100, sta, (sta & 0x0f00) >> 8, (sta & 0x03f0) >> 4,
			lcap, (lcap & 0x0f00) >> 8, (lcap & 0x03f0) >> 4);
		if (((sta & 0x03f0) >> 4) >= 3) {
			pr_info("p104x8: ширина выросла до x%u\n", (sta & 0x03f0) >> 4);
			break;
		}
		msleep(100);
	}

	/* --- 5) fallback: root retrain --------------------------------- */
	sta = 0;
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKSTA, &sta);
	if (((sta & 0x03f0) >> 4) < 3) {
		cap_root = g_root ? pci_find_capability(g_root, PCI_CAP_ID_EXP) : 0;
		if (cap_root) {
			u16 rlc = 0;
			pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rlc);
			pr_info("p104x8: root LNKCTL %04x -> %04x (retrain)\n",
				rlc, rlc | 0x20);
			pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL,
					       rlc | 0x20);
			msleep(500);
		}
	}

	dump_state("x8live-after");
	return 0;
}

static int do_retrain(void)
{
	u16 lc = 0;
	int cap;

	if (!g_root) {
		pr_err("p104x8: root не найден\n");
		return -ENODEV;
	}
	cap = pci_find_capability(g_root, PCI_CAP_ID_EXP);
	if (!cap) {
		pr_err("p104x8: у root нет PCIe capability\n");
		return -ENODEV;
	}
	pci_read_config_word(g_root, cap + PCI_EXP_LNKCTL, &lc);
	pr_info("p104x8: root cap=%x LNKCTL %04x -> %04x (Retrain bit5)\n",
		cap, lc, lc | 0x20);
	pci_write_config_word(g_root, cap + PCI_EXP_LNKCTL, lc | 0x20);
	msleep(100);
	dump_state("retrain");
	return 0;
}

static int do_linkdisable(void)
{
	u16 lc = 0, rb = 0;
	u32 bar0 = 0, cmd = 0;
	int cap, cap_ep, i;
	bool trained = false;

	if (!g_root) {
		pr_err("p104x8: root не найден\n");
		return -ENODEV;
	}
	cap = pci_find_capability(g_root, PCI_CAP_ID_EXP);
	if (!cap) {
		pr_err("p104x8: у root нет PCIe capability\n");
		return -ENODEV;
	}

	/* Сохраняем config space GPU ДО Link Disable: после пульса Linux
	 * сбрасывает Command (MEM|MASTER) и BAR0 -> чтение даёт 0xFFFFFFFF. */
	if (g_gpu) {
		pci_save_state(g_gpu);
		pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);
		pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
		pr_info("p104x8: pre-LD GPU BAR0=%08x Command=%08x\n", bar0, cmd);
	}

	pci_read_config_word(g_root, cap + PCI_EXP_LNKCTL, &lc);
	g_saved_lnkctl = lc;
	pr_info("p104x8: root cap=%x LNKCTL %04x -> %04x (Link Disable bit4), 50 ms\n",
		cap, lc, lc | 0x10);
	/* Сбрасываем Autonomous Bandwidth Management (бит10) и Autonomous BW
	 * Interrupt (бит11): на серверном Haswell-EP root-порту они стоят
	 * (LnkCtl=0x0c40), а на ПК-порту (0x0043) — нет. Эти auto-механизмы
	 * удерживают линк на меньшей ширине при рассогласовании полосы
	 * (порт x8@8GT/s vs EP x8@5GT/s). */
	if (lc & 0x0c00) {
		u16 clr = lc & ~0x0c00u;
		pr_info("p104x8: снимаем Autonomous BW Mgmt/Int (биты 10-11): %04x -> %04x\n",
			lc, clr);
		pci_write_config_word(g_root, cap + PCI_EXP_LNKCTL, clr);
		msleep(50);
		pci_read_config_word(g_root, cap + PCI_EXP_LNKCTL, &lc);
		pr_info("p104x8: LNKCTL после снятия auto-mgmt = %04x\n", lc);
		g_saved_lnkctl = lc;
	}
	pci_write_config_word(g_root, cap + PCI_EXP_LNKCTL, lc | 0x10);
	msleep(50);
	pci_read_config_word(g_root, cap + PCI_EXP_LNKCTL, &rb);
	pr_info("p104x8: LNKCTL readback после assert = %04x\n", rb);
	pci_write_config_word(g_root, cap + PCI_EXP_LNKCTL, (rb & ~0x10) | (g_saved_lnkctl & 0x00f0));
	pr_info("p104x8: root LNKCTL -> %04x (Link Enable), ожидание 1000 ms\n",
		(rb & ~0x10) | (g_saved_lnkctl & 0x00f0));
	msleep(1000);

	/* Ждём завершения тренировки LTSSM: бит 11 (Link Training) в LnkSta
	 * должен сброситься в 0. До 1500 мс. */
	if (g_gpu) {
		cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
		for (i = 0; i < 30; i++) {
			u16 sta = 0;
			if (cap_ep) {
				pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKSTA, &sta);
				if (!(sta & 0x0800)) {
					trained = true;
					pr_info("p104x8: LTSSM обучен после %d мс (LnkSta=%04x)\n",
						i * 50, sta);
					break;
				}
			}
			msleep(50);
		}
		if (!trained)
			pr_warn("p104x8: Link Training не сбросился за 1500 мс\n");
	}
	/* Восстанавливаем config space GPU: BAR0 + Command (MEM|MASTER).
	 * Без этого любое чтение BAR0 даёт 0xFFFFFFFF. */
	if (g_gpu) {
		u32 rb_bar = 0, rb_cmd = 0;

		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
		msleep(10);
		pci_write_config_dword(g_gpu, PCI_COMMAND,
			cmd | PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER);
		msleep(20);
		pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &rb_bar);
		pci_read_config_dword(g_gpu, PCI_COMMAND, &rb_cmd);
		pr_info("p104x8: post-LD restore BAR0 %08x->%08x Command %08x->%08x\n",
			bar0, rb_bar, cmd, rb_cmd);
		/* pci_restore_state как второй путь (страховка). */
		pci_restore_state(g_gpu);
		msleep(10);
		pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &rb_bar);
		pci_read_config_dword(g_gpu, PCI_COMMAND, &rb_cmd);
		pr_info("p104x8: после pci_restore_state BAR0=%08x Command=%08x\n",
			rb_bar, rb_cmd);
	}

	msleep(200);
	dump_state("linkdisable");
	return 0;
}

/* Рабочий рецепт Gen2 для P104-100 (apply_gen2_width.py LIVE_GROUP,
 * проверен 2026-10-28/29). Порядок «нельзя менять».
 * ВАЖНО: применяются МАСКИ (не OR!), и каждая запись — с read-back.
 *   0x8872C  mask 0x0000000F -> 0x00000006  XVE_FUSE_OVERRIDE=6
 *   0x2241C  mask 0x00000081 -> 0x00000081  PTOP_FS4 bits0,7 (live-декларация)
 *   0x8841C  mask 0x00006000 -> 0x00000000  сбросить GEN2_DIS (bits14:13)
 *   0x8C2C0  mask 0x00000004 -> 0x00000000  CYA_0 bit2 (DIS_G2)=0
 *   0x8C300  mask 0x00000010 -> 0x00000000  CYA_1 bit4=0
 *   0x8C040  mask 0x000C0000 -> 0x00040000  SPEED[19:18]=0b01 (5 GT/s)
 *   0x8C1C0  mask 0x000F0000 -> 0x00020000  LCTRL_2[19:16]=2 (5 GT/s)
 *   0x88610  mask 0x00001001 -> 0x00000001  VSEC_HIER
 */
struct pr5_live {
	u32 off;
	u32 mask;
	u32 val;
	const char *name;
};

static const struct pr5_live live_group[] = {
	{ 0x8872C, 0x0000000Fu, 0x00000006u, "XVE_FUSE_OVERRIDE=6" },
	{ 0x2241C, 0x00000081u, 0x00000081u, "PTOP_FS4 bits0,7=1" },
	{ 0x8841C, 0x00006000u, 0x00000000u, "PRIV_MISC_1 GEN2_DIS=0" },
	{ 0x8C2C0, 0x00000004u, 0x00000000u, "CYA_0 bit2 DIS_G2=0" },
	{ 0x8C300, 0x00000010u, 0x00000000u, "CYA_1 bit4=0" },
	{ 0x8C040, 0x000C0000u, 0x00040000u, "SPEED[19:18]=5GT/s" },
	{ 0x8C1C0, 0x000F0000u, 0x00020000u, "LCTRL_2[19:16]=5GT/s" },
	{ 0x88610, 0x00001001u, 0x00000001u, "VSEC_HIER" },
};

static int do_gen2live(void)
{
	u32 v, nv;
	int i, rc, round, cap_ep;

	if (!g_bar || !g_gpu)
		return -ENODEV;

	cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
	if (!cap_ep) {
		pr_err("p104x8: PCIe capability не найдена\n");
		return -ENODEV;
	}

	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не отвечает, abort\n");
		return rc;
	}

	dump_state("gen2live-before");

	/* До 3 раундов: пока EP не объявит Gen2 в LnkCap2 (bits[2:1]=0b11). */
	for (round = 1; round <= 3; round++) {
		for (i = 0; i < ARRAY_SIZE(live_group); i++) {
			u32 mask = live_group[i].mask;
			u32 val = live_group[i].val;
			/* PC-project style: keep bit13 (0x2000) set - the reference
			 * holds 0xC0B4AD00; clearing it here broke the RM init. */
			if (g_pck_style && live_group[i].off == OFF_CONFIG) {
				mask = 0x00004000u;
				val = 0x00000000u;
			}
			v = readl(g_bar + live_group[i].off);
			nv = (v & ~mask) | val;
			if (nv != v)
				writel(nv, g_bar + live_group[i].off);
			msleep(20);
			if (readl(g_bar + live_group[i].off) != nv) {
				pr_err("p104x8: %s (%08x) readback mismatch: wrote %08x got %08x\n",
					live_group[i].name, live_group[i].off, nv,
					readl(g_bar + live_group[i].off));
				return -EINVAL;
			}
			pr_info("p104x8: [r%d] %s: %08x -> %08x\n", round,
				live_group[i].name, v, nv);
		}

		/* Наблюдаем LnkCap2 (cap+0x2C): Gen2-декларация = bits[2:1]=0b11 */
		if (cap_ep) {
			u16 lcap2 = 0;
			pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCAP2,
					     &lcap2);
			pr_info("p104x8: [r%d] EP LnkCap2 = %04x (Gen2-декл. %s)\n",
				round, lcap2,
				((lcap2 & 0x0006u) == 0x0006u) ? "ЕСТЬ" : "нет");
			if ((lcap2 & 0x0006u) == 0x0006u) {
				pr_info("p104x8: Gen2-декларация за锁存ена, идём дальше\n");
				break;
			}
		}
		msleep(300);
	}

	/* TLS на обоих концах + retrain на root-порту. */
	do_lnkctl2();

	msleep(1000);
	dump_state("gen2live-after");
	return 0;
}

static int do_gen2exact(void)
{
	u32 v;
	int rc;

	/* 1. Точный PR5 + arm с COMMIT(bit22) */
	rc = do_pr5exact();
	if (rc)
		return rc;

	/* 2. Link Disable -> должен поднять ширину.
	 * Внутри: save_state, LTSSM-wait, restore BAR0+Command. */
	rc = do_linkdisable();
	if (rc)
		return rc;

	/* Проверяем, восстановился ли BAR0. Если нет — BAR0 ушёл в
	 * 0xFFFFFFFF и MMIO-шаги (Gen2) читать бессмысленно. */
	rc = wait_bar0_alive();
	if (rc) {
		pr_err("p104x8: BAR0 не восстановился после Link Disable, abort\n");
		return rc;
	}
	pr_info("p104x8: BAR0 жив после Link Disable, продолжаем Gen2\n");

	/* 3. Gen2: EP LnkCtl2=0x0022, RP LnkCtl2=0x0042, 0x8C040=arm->Gen2 */
	do_lnkctl2();

	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: 0x8C040 before gen2 %08x\n", v);
	writel(LINKCFG_GEN2_X8, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 gen2 -> %08x (readback %08x)\n",
		LINKCFG_GEN2_X8, readl(g_bar + OFF_LINKCFG0));

	writel(LINKCFG_GEN2_CM, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: 0x8C040 commit -> %08x (readback %08x)\n",
		LINKCFG_GEN2_CM, readl(g_bar + OFF_LINKCFG0));

	msleep(1000);
	dump_state("gen2exact-final");
	return 0;
}

/* ============================================================
 * do_p2width() — полный порт width-фазы P2UNLOCK (kagenouReal/P2UNLOCK)
 *
 * Рецепт взят из p2unlock-linux.py (порт P2UNLOCK на Linux) и из
 * issue #3 (MoesMo: x16 на GTX-1080-layout P104-100 после перепайки
 * конденсаторов и перестановки strap'ов).
 *
 * Ключевое отличие от Link Disable: используется SBR (Secondary Bus
 * Reset, Bridge Control bit6) — это полноценный «禁用→启用» (устройство
 * уходит с шины и возвращается), а НЕ обрыв линка. Именно SBR
 * позволяет PCIe-ядру EP пере-инициализировать capability-декларацию.
 *
 * Порядок (как в p2unlock-linux.py):
 *   1. policy_intent -> 0x8C040
 *   2. root BRCTL (0x3E) = 0x0040   (SBR assert)
 *   3. root BRCTL (0x3E) = 0x0000   (SBR release)
 *   4. GPU BAR0 restore (0x10)
 *   5. GPU cmd (0x04) = 0x0002       (Memory Space on)
 *   6. 0x8C040 = width_value
 *   7. GPU cmd (0x04) = 0x0000       (Memory Space OFF -> BAR0 dark)
 *   8. root LNKCTL = (cur & ~0x50) | 0x50   (retrain+sync)
 *   9. root LNKCTL = (cur & ~0x50) | 0x40   (restore)
 *  10. GPU 0x10 = 0
 *  11. GPU 0x10 = BAR0, cmd = 0x0006       (restore)
 *
 * Ширина: x8 = 0x40089000, x16 = 0x80089000 (width_finish для x8 нет).
 * ============================================================ */
#define P2_BRCTL_OFF   0x3E	/* Bridge Control root-порта, bit6 = SBR */
#define P2_LNKCTL_OFF  0xA0	/* PCIe Link Control root-порта (cap 0x90 + 0x10) */

static int revive_gpu(void);

/* --- prep: bring the card to a state the nvidia driver can bind -------
 * Before the nvidia driver ever touches the P104 we put it into the state
 * the driver would have created:
 *   - power state D0
 *   - a valid BAR0 base (0xDE000000 on this board)
 *   - PCI_COMMAND = Memory Space + Bus Master (0x0006)
 * The recipe (p2width8) needs exactly that, because on an unbound card
 * every BAR0 read returns 0xFFFFFFFF and nothing gets written.
 */
static int do_prep(void)
{
	u32 cmd = 0, bar0 = 0, probe = 0;

	if (!g_gpu)
		return -ENODEV;

	pci_enable_device(g_gpu);
	pci_set_power_state(g_gpu, PCI_D0);
	msleep(50);

	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);
	if (bar0 == 0 || bar0 == 0xFFFFFFFFu) {
		bar0 = 0xDE000000u;
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
		pr_info("p104x8: [prep] BAR0 base restored -> %08x\n", bar0);
	}
	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_write_config_dword(g_gpu, PCI_COMMAND, cmd | 0x0006u);
	msleep(50);

	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);
	probe = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: [prep] BAR0=%08x CMD=%08x probe=%08x\n",
		bar0, cmd, probe);
	return 0;
}

/* --- restorecfg: put the full PCI config space back --------------------
 * After the recipe the module leaves BAR0 zeroed and Memory Space off.
 * We restore BAR0..BAR5 and COMMAND=0x0006 so the nvidia driver sees a
 * completely normal device when it binds it for the first time.
 */
static int do_restorecfg(void)
{
	u32 bar = 0, cmd = 0;
	int i;

	if (!g_gpu)
		return -ENODEV;

	for (i = 0; i < 6; i++) {
		pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0 + i * 4, &bar);
		pr_info("p104x8: [restorecfg] BAR%d = %08x\n", i, bar);
	}

	/* BAR0 must carry its base address */
	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar);
	if (bar == 0 || bar == 0xFFFFFFFFu) {
		bar = 0xDE000000u;
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar);
		pr_info("p104x8: [restorecfg] BAR0 -> %08x\n", bar);
	}

	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_write_config_dword(g_gpu, PCI_COMMAND, cmd | 0x0006u);
	msleep(50);

	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar);
	pr_info("p104x8: [restorecfg] BAR0=%08x CMD=%08x probe=%08x\n",
		bar, cmd, readl(g_bar + OFF_LINKCFG0));
	return 0;
}

static int do_p2width_ex(u32 width_value, int use_sbr)
{
	u32 cur, policy, bar0 = 0, v;
	u16 w = 0, rb = 0;
	int cap_ep, cap_root, rc;

	if (!g_bar || !g_gpu || !g_root)
		return -ENODEV;

	cap_ep = pci_find_capability(g_gpu, PCI_EXP_TYPE_ENDPOINT);
	if (!cap_ep)
		cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
	cap_root = pci_find_capability(g_root, PCI_CAP_ID_EXP);
	if (!cap_ep || !cap_root)
		return -ENODEV;

	/* --- RECOVER AN UNBOUND CARD -------------------------------------
	 * When the card was unbound from the nvidia driver the kernel cleared
	 * Memory Space Enable in the command register, so every BAR0 read
	 * returns 0xFFFFFFFF and the whole recipe is a no-op.
	 * Re-enable the device and Memory Space first, and make sure BAR0 still
	 * carries its base address in config space.
	 */
	if (readl(g_bar + OFF_LINKCFG0) == 0xFFFFFFFFu) {
		u32 cmd = 0, barbase = 0;

		pci_enable_device(g_gpu);
		pci_set_power_state(g_gpu, PCI_D0);
		msleep(50);

		pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &barbase);
		if ((barbase & 1u) || barbase == 0 || barbase == 0xFFFFFFFFu) {
			/* BAR0 base was wiped -> restore the known mapping */
			barbase = 0xDE000000u;
			pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, barbase);
			pr_info("p104x8: [p2width] BAR0 base restored -> %08x\n", barbase);
		}
		pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
		if (!(cmd & 0x0002u)) {
			pci_write_config_dword(g_gpu, PCI_COMMAND, cmd | 0x0002u);
			pr_info("p104x8: [p2width] Memory Space enabled (cmd %08x)\n", cmd);
		}
		msleep(50);
		pr_info("p104x8: [p2width] BAR0 probe -> %08x\n",
			readl(g_bar + OFF_LINKCFG0));
	}

	/* --- revive an unbound card: the kernel dropped it completely -----
	 * After an unbind the EP stops answering config space (COMMAND=0,
	 * capability reads back 0xFFFF) and the nvidia driver can never bind
	 * it again. A Secondary Bus Reset through the root port wakes the
	 * endpoint up; afterwards we re-assert BAR0 and Memory Space.
	 */
	if (readl(g_bar + OFF_LINKCFG0) == 0xFFFFFFFFu)
		revive_gpu();

	cur = readl(g_bar + OFF_LINKCFG0);
	policy = (cur & ~(0xF8000000u | 0x00580000u)) |
		 (width_value & 0xF8000000u) | 0x00080000u;
	pr_info("p104x8: [p2width] linkcfg0 %08x -> policy %08x (width_value %08x)\n",
		cur, policy, width_value);
	writel(policy, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: [p2width] readback %08x\n", readl(g_bar + OFF_LINKCFG0));

	/* --- ПОДГОТОВКА ДО SBR: чтобы после ресета карта сразу поднялась в Gen2.
	 * ПК-рецепт (docs/技术细节.md + 研究过程记录.md):
	 *   0x8841C: 置 bit11/13, 清 bit12/14   (Gen2 enable)
	 *   0x8841C bit15 = «置位者» — значение, лочится в Gen2 ПОСЛЕ ресета
	 *   0x88610: 清 bit12, 置 bit0
	 *   0x8872C = 6  (LTSSM trigger)
	 *   0x8E110/0x8E11C/0x8E120/0x8E12C = 1 / 4 / 0 / 0x00200000 (XP3G override)
	 *   0x8C040: SPEED[19:18]=1 + bit0 (COMMIT)
	 * После SBR эти регистры сбрасываются, поэтому ставим их ДО ресета. */
	{
		u32 cfg = readl(g_bar + OFF_CONFIG);
		u32 cfg_new;
		if (g_pck_style) {
			/* PC-project formula (gen2kr.c push_fn step 1):
			 *   CONFIG = (v | bit11 | bit13 | bit15) & ~(bit12 | bit14)
			 * The previous local formula was the exact inverse
			 * (it cleared bit13 and set bit12) - that is why the RM
			 * rejected the card on 8 lanes.  */
			cfg_new = (cfg | 0x0000A800u) & ~0x00005000u;
		} else {
			cfg_new = (cfg & ~0x00006000u) | 0x00001800u | 0x00008000u;
		}
		writel(cfg_new, g_bar + OFF_CONFIG);
		msleep(20);
		pr_info("p104x8: [p2width] 0x8841C %08x -> %08x (PR5 bit11|13|15)\n",
			cfg, readl(g_bar + OFF_CONFIG));

		writel(PR5_LTSSM_TARGET, g_bar + OFF_LTSSM);
		msleep(20);
		pr_info("p104x8: [p2width] 0x8872C -> %08x\n", readl(g_bar + OFF_LTSSM));

		/* XP3G override: 0x8E110=1, 0x8E11C=4, 0x8E120=0, 0x8E12C=0x00200000 */
		writel(0x00000001u, g_bar + 0x8E110);
		writel(0x00000004u, g_bar + 0x8E11C);
		writel(0x00000000u, g_bar + 0x8E120);
		writel(0x00200000u, g_bar + 0x8E12C);
		msleep(20);
		pr_info("p104x8: [p2width] XP3G: 0x8E110=%08x 0x8E11C=%08x 0x8E120=%08x 0x8E12C=%08x\n",
			readl(g_bar + 0x8E110), readl(g_bar + 0x8E11C),
			readl(g_bar + 0x8E120), readl(g_bar + 0x8E12C));

		/* --- PC-project unlock declaration (gen2kr.c push_fn, steps 1+2) ---
		 * The PC reference does these two writes and we did NOT:
		 *   0x88610 (VSEC_HIERARCHY): clear bit12, set bit0
		 *   0x8C2C0  (CYA_0):          clear bit2 (DIS_G2)
		 * Without them the Resource Manager may reject the card
		 * (RmInitAdapter failed 0x24:0x72:1603) when it comes up on 8 lanes.
		 */
		if (g_pck_style) {
			u32 vs = readl(g_bar + 0x88610);
			writel((vs & ~0x00001000u) | 0x00000001u, g_bar + 0x88610);
			msleep(20);
			pr_info("p104x8: [p2width] PCK VSEC 0x88610 %08x -> %08x\n",
				vs, readl(g_bar + 0x88610));

			u32 cya = readl(g_bar + 0x8C2C0);
			writel(cya & ~0x00000004u, g_bar + 0x8C2C0);
			msleep(20);
			pr_info("p104x8: [p2width] PCK CYA 0x8C2C0 %08x -> %08x (DIS_G2 cleared)\n",
				cya, readl(g_bar + 0x8C2C0));
		}

		/* LCTRL_2[19:16] = 2 (5 GT/s) */
		{
			u32 l = readl(g_bar + 0x8C1C0);
			writel((l & ~0x000F0000u) | 0x00020000u, g_bar + 0x8C1C0);
			msleep(20);
			pr_info("p104x8: [p2width] 0x8C1C0 %08x -> %08x\n",
				l, readl(g_bar + 0x8C1C0));
		}
	}

	/* BAR0 base для восстановления */
	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);
	pr_info("p104x8: [p2width] BAR0 base %08x\n", bar0);

	/* --- OPTIONAL arm strap, applied BEFORE the SBR -------------------
	 * g_use_arm is set by the "p2width8_arm" command only.  The ARM
	 * registers must be in place before the endpoint restart, otherwise
	 * the card comes out of the restart advertising x8 but without a
	 * trained/equalised x8 link (0x8872C LTSSM stays 0, 0x8841C bit11
	 * stays 0) and the NVIDIA RM rejects the device with
	 * "RmInitAdapter failed (0x24:0x72:1603)".
	 */
	if (g_use_arm) {
		int arc = arm_write();
		pr_info("p104x8: [p2width] ARM strap before SBR: rc=%d\n", arc);
		dump_state("arm-before-sbr");
	}

	/* --- 2/3: SBR assert/release на root-порте ---
	 * SBR перезапускает EP: capability переинициализируется, и драйвер
	 * nvidia теряет handle (nvidia-smi перестаёт видеть карту).
	 * Режим без SBR (use_sbr == 0) оставляет EP живым: меняются только
	 * ARM-регистры, 0x8C040 и root retrain. */
	if (use_sbr) {
		pci_read_config_word(g_root, P2_BRCTL_OFF, &w);
		pr_info("p104x8: [p2width] root BRCTL %04x -> SBR assert 0040\n", w);
		pci_write_config_word(g_root, P2_BRCTL_OFF, (u16)(w | 0x0040u));
		msleep(100);
		pci_read_config_word(g_root, P2_BRCTL_OFF, &rb);
		pr_info("p104x8: [p2width] root BRCTL after assert = %04x\n", rb);
		pci_write_config_word(g_root, P2_BRCTL_OFF, (u16)(rb & ~0x0040u));
		msleep(100);
		pci_read_config_word(g_root, P2_BRCTL_OFF, &rb);
		pr_info("p104x8: [p2width] root BRCTL after release = %04x\n", rb);

		/* --- 4: GPU BAR0 restore --- */
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
		msleep(30);
	} else {
		pr_info("p104x8: [p2width] SBR SKIPPED (no-SBR mode)\n");
	}

	/* --- 5: Memory Space on --- */
	pci_read_config_word(g_gpu, PCI_COMMAND, &w);
	pci_write_config_word(g_gpu, PCI_COMMAND, (u16)(w | 0x0002u));
	msleep(30);
	pci_read_config_word(g_gpu, PCI_COMMAND, &rb);
	pr_info("p104x8: [p2width] GPU cmd = %04x\n", rb);

	/* --- 6: width value --- */
	writel(width_value, g_bar + OFF_LINKCFG0);
	msleep(50);
	pr_info("p104x8: [p2width] linkcfg0 = %08x (readback %08x)\n",
		width_value, readl(g_bar + OFF_LINKCFG0));

	/* --- 7: Memory Space OFF (BAR0 dark) ---
	 * Режим 2 (SBR без гашения BAR0): BAR0 карты остаётся живым всё время,
	 * чтобы драйвер nvidia не потерял handle. */
	if (use_sbr != 2) {
		pci_write_config_word(g_gpu, PCI_COMMAND, 0x0000u);
		msleep(50);
		pci_read_config_word(g_gpu, PCI_COMMAND, &rb);
		pr_info("p104x8: [p2width] GPU cmd (MS off) = %04x\n", rb);
	} else {
		pr_info("p104x8: [p2width] Memory Space stays ON (SBR-nogate mode)\n");
	}

	/* --- 8/9: root Link Control retrain+sync, затем restore --- */
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &w);
	pr_info("p104x8: [p2width] root LNKCTL %04x -> retrain+sync\n", w);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL,
			      (u16)((w & ~0x0050u) | 0x0050u));
	msleep(100);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rb);
	pr_info("p104x8: [p2width] root LNKCTL = %04x\n", rb);
	msleep(500);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL,
			      (u16)((rb & ~0x0050u) | 0x0040u));
	msleep(200);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rb);
	pr_info("p104x8: [p2width] root LNKCTL restored = %04x\n", rb);

	/* --- 10/11: GPU BAR0 = 0, потом restore --- */
	if (use_sbr != 2) {
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, 0);
		msleep(50);
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
	} else {
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
		msleep(20);
	}
	pci_write_config_word(g_gpu, PCI_COMMAND, 0x0006u);
	msleep(500);
	pci_read_config_word(g_gpu, PCI_COMMAND, &rb);
	pr_info("p104x8: [p2width] GPU cmd restored = %04x\n", rb);

	/* --- результат --- */
	/* NOTE: do NOT call do_epinit() here.  Doing so (module build 02:54)
	 * made the server die with "Connection reset by peer" right inside
	 * p2width8_nogate - i.e. pci_enable_device()/pci_set_power_state() on
	 * a device that is not owned by any driver is fatal on this box.
	 * `epinit` stays available as a standalone command, to be run only
	 * when a bind is going to follow. */
	rc = wait_bar0_alive();
	pr_info("p104x8: [p2width] bar0 alive rc=%d\n", rc);
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCAP, &w);
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKSTA, &rb);
	pr_info("p104x8: [p2width] EP LNKCAP=%04x LNKSTA=%04x (width=%u speed=%u)\n",
		w, rb, (rb >> 20) & 0x3Fu, (rb >> 16) & 0xFu);
	v = readl(g_bar + OFF_LINKWID);
	pr_info("p104x8: [p2width] 0x8C080=%08x 0x8C140=%08x\n",
		v, readl(g_bar + 0x8C140));
	dump_state("p2width-final");
	return 0;
}

/* ----------------------------------------------------------------------
 * decl8 - DECLARE ONLY.  Writes nothing but the BAR0 LINKCFG0 register
 * (0x8C040) and, optionally, the LCTRL_2 speed register (0x8C1C0).
 * NO SBR, NO config-space writes, NO BAR0 restore, NO COMMAND fixups.
 *
 * This is the vector that survived the bisection:
 *   - on a live nvidia-owned card, writing 0x8C040 = 0x40089000 changes
 *     LNKCAP from 0x3c41 (max x4) to 0x3c81 (max x8) and the driver does
 *     NOT complain (no Xid, nvidia-smi still lists the P104);
 *   - every failing recipe so far (p2width8_nogate, x8only, x8arm, x4arm,
 *     min4) additionally performed an SBR and/or rewrote BAR0/PCI_COMMAND,
 *     and every one of them ended in "RmInitAdapter failed (0x24:0x72:1603)".
 * So the RM failure is caused by the SBR / config-space mangling, NOT by the
 * x8 declaration.
 * ---------------------------------------------------------------------- */
static int do_decl(u32 width_value, int do_speed)
{
	u32 cur;

	if (!g_bar || !g_gpu)
		return -ENODEV;

	cur = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: [decl] linkcfg0 %08x -> %08x\n", cur, width_value);
	writel(width_value, g_bar + OFF_LINKCFG0);
	msleep(50);
	pr_info("p104x8: [decl] readback %08x\n", readl(g_bar + OFF_LINKCFG0));

	if (do_speed) {
		u32 l = readl(g_bar + 0x8C1C0);
		writel((l & ~0x000F0000u) | 0x00020000u, g_bar + 0x8C1C0);
		msleep(50);
		pr_info("p104x8: [decl] 0x8C1C0 %08x -> %08x\n", l,
			readl(g_bar + 0x8C1C0));
	}

	dump_state("decl");
	return 0;
}

/* ----------------------------------------------------------------------
 * sbr_only - perform a Secondary Bus Reset on the root port and NOTHING
 * else.  No BAR0 darkening, no PCI_COMMAND rewrite, no LINKCFG0 writes,
 * no config-space restore.
 *
 * Rationale: every recipe that ended in "RmInitAdapter failed
 * (0x24:0x72:1603)" performed an SBR *and* mangled the config space
 * (BAR0 -> 0xDE000000, COMMAND -> 0x0006).  The "decl8" run - which only
 * wrote 0x8C040 in BAR0 - passed RM init with the card alive in nvidia-smi.
 * So the config-space mangling is what the RM chokes on, and the SBR has
 * to be isolated from it.
 * ---------------------------------------------------------------------- */
static int do_sbr_only(void)
{
	u16 w = 0, rb = 0;

	if (!g_gpu || !g_root)
		return -ENODEV;

	pci_read_config_word(g_root, P2_BRCTL_OFF, &w);
	pr_info("p104x8: [sbr] root BRCTL %04x -> %04x\n", w, (u16)(w | 0x0040u));
	pci_write_config_word(g_root, P2_BRCTL_OFF, (u16)(w | 0x0040u));
	msleep(150);
	pci_read_config_word(g_root, P2_BRCTL_OFF, &rb);
	pci_write_config_word(g_root, P2_BRCTL_OFF, (u16)(rb & ~0x0040u));
	msleep(150);
	pr_info("p104x8: [sbr] done, BRCTL=%04x\n", rb);

	dump_state("sbr-only");
	return 0;
}

static int do_p2width(u32 width_value)
{
	return do_p2width_ex(width_value, 1);
}

/* Recipe without the Secondary Bus Reset: the endpoint is never restarted,
 * so the nvidia driver keeps its handle. */
static int do_p2width_nosbr(u32 width_value)
{
	return do_p2width_ex(width_value, 0);
}

/* SBR (the endpoint restart that actually trains the 8 lanes) but WITHOUT
 * darkening BAR0 in the middle of the recipe. The driver keeps its handle
 * as long as BAR0 never goes away. */
static int do_p2width_nogate(u32 width_value)
{
	return do_p2width_ex(width_value, 2);
}

/* ------------------------------------------------------------------------
 * recipe_min - the ABSOLUTE MINIMUM needed to get the endpoint onto the
 * requested width:
 *   1. 0x8841C |= bit11      (arm bit)
 *   2. 0x8872C = 6           (LTSSM trigger)
 *   3. 0x8C040 = width_value (width declaration)
 *   4. SBR on the root port  (this is what trains the lanes)
 * Nothing else: no XP3G override, no 0x8C1C0, no CYA, no VSEC, no 0x8B980,
 * no GASKET, no speed group.  Used to bisect WHICH recipe write makes the
 * NVIDIA RM refuse the card ("RmInitAdapter failed 0x24:0x72:1603").
 * ---------------------------------------------------------------------- */
static int do_recipe_min(u32 width_value, int do_speed)
{
	u32 cur, v, bar0 = 0;
	u16 w = 0, rb = 0;
	int cap_ep, cap_root, rc;

	if (!g_bar || !g_gpu || !g_root)
		return -ENODEV;

	cap_ep = pci_find_capability(g_gpu, PCI_EXP_TYPE_ENDPOINT);
	if (!cap_ep)
		cap_ep = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
	cap_root = pci_find_capability(g_root, PCI_CAP_ID_EXP);
	if (!cap_ep || !cap_root)
		return -ENODEV;

	if (readl(g_bar + OFF_LINKCFG0) == 0xFFFFFFFFu)
		revive_gpu();

	cur = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: [min] linkcfg0 %08x -> %08x\n", cur, width_value);
	writel(width_value, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: [min] readback %08x\n", readl(g_bar + OFF_LINKCFG0));

	/* arm-lite: only bit11 in 0x8841C and LTSSM = 6 */
	v = readl(g_bar + OFF_CONFIG);
	writel(v | PR5_CONFIG_BIT11, g_bar + OFF_CONFIG);
	msleep(20);
	pr_info("p104x8: [min] 0x8841C %08x -> %08x\n", v,
		readl(g_bar + OFF_CONFIG));

	writel(PR5_LTSSM_TARGET, g_bar + OFF_LTSSM);
	msleep(20);
	pr_info("p104x8: [min] 0x8872C -> %08x\n", readl(g_bar + OFF_LTSSM));

	if (do_speed) {
		/* only the "LCTRL_2 speed" write, nothing else */
		u32 l = readl(g_bar + 0x8C1C0);
		writel((l & ~0x000F0000u) | 0x00020000u, g_bar + 0x8C1C0);
		msleep(20);
		pr_info("p104x8: [min] 0x8C1C0 %08x -> %08x\n", l,
			readl(g_bar + 0x8C1C0));
	}

	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);

	/* SBR */
	pci_read_config_word(g_root, P2_BRCTL_OFF, &w);
	pci_write_config_word(g_root, P2_BRCTL_OFF, (u16)(w | 0x0040u));
	msleep(100);
	pci_read_config_word(g_root, P2_BRCTL_OFF, &rb);
	pci_write_config_word(g_root, P2_BRCTL_OFF, (u16)(rb & ~0x0040u));
	msleep(100);
	pr_info("p104x8: [min] SBR done, BRCTL=%04x\n", rb);

	pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
	msleep(30);
	pci_read_config_word(g_gpu, PCI_COMMAND, &w);
	pci_write_config_word(g_gpu, PCI_COMMAND, (u16)(w | 0x0002u));
	msleep(30);

	writel(width_value, g_bar + OFF_LINKCFG0);
	msleep(50);
	pr_info("p104x8: [min] linkcfg0 = %08x (readback %08x)\n", width_value,
		readl(g_bar + OFF_LINKCFG0));

	/* root retrain */
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &w);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL,
			      (u16)((w & ~0x0050u) | 0x0020u));
	msleep(200);
	pci_read_config_word(g_root, cap_root + PCI_EXP_LNKCTL, &rb);
	pci_write_config_word(g_root, cap_root + PCI_EXP_LNKCTL,
			      (u16)((rb & ~0x0050u) | 0x0040u));
	msleep(200);

	pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
	msleep(20);
	pci_write_config_word(g_gpu, PCI_COMMAND, 0x0006u);
	msleep(500);

	rc = wait_bar0_alive();
	pr_info("p104x8: [min] bar0 alive rc=%d\n", rc);
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKCAP, &w);
	pci_read_config_word(g_gpu, cap_ep + PCI_EXP_LNKSTA, &rb);
	pr_info("p104x8: [min] EP LNKCAP=%04x LNKSTA=%04x\n", w, rb);
	dump_state("recipe-min");
	return 0;
}

/* Wake a card that the kernel dropped completely (unbound / COMMAND=0).
 * Secondary Bus Reset through the root port wakes the endpoint up; then
 * BAR0 base and Memory Space are re-asserted so that the nvidia driver
 * can bind the card again.
 * Returns 0 when the card answers config space afterwards. */
/* --- epinit: bring the endpoint back to D0 WITHOUT a second SBR ---
 * After the recipe's SBR the endpoint drops into D3 and stops answering
 * config-space reads (LNKCAP reads back as 0xffff). The nvidia driver then
 * hangs in D-state on bind. revive_gpu() fixes the config space but it
 * performs ANOTHER SBR, which would undo the x8 training.
 * This does the same job without touching the bridge:
 *   D0 + valid BAR0 + PCI_COMMAND = 0x0006
 */
static int do_epinit(void)
{
	u32 cmd = 0, bar0 = 0;
	u16 lnkcap = 0;

	if (!g_gpu)
		return -ENODEV;

	pci_enable_device(g_gpu);
	pci_set_power_state(g_gpu, PCI_D0);
	msleep(100);

	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);
	if (bar0 == 0 || bar0 == 0xFFFFFFFFu) {
		bar0 = 0xDE000000u;
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, bar0);
		pr_info("p104x8: [epinit] BAR0 base restored -> %08x\n", bar0);
	}
	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_write_config_dword(g_gpu, PCI_COMMAND, cmd | 0x0006u);
	msleep(100);

	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &bar0);
	{
		int cap = pci_find_capability(g_gpu, PCI_CAP_ID_EXP);
		if (cap)
			pci_read_config_word(g_gpu, cap + PCI_EXP_LNKCAP, &lnkcap);
		else
			lnkcap = 0xFFFF;
	}
	pr_info("p104x8: [epinit] BAR0=%08x CMD=%08x LNKCAP=%04x%s\n",
		bar0, cmd, lnkcap,
		lnkcap == 0xFFFF ? "  <-- CONFIG SPACE STILL DEAD" : "");
	return (lnkcap == 0xFFFF) ? -EIO : 0;
}
static int revive_gpu(void)
{
	u32 cmd = 0, barbase = 0, probe = 0;
	u8 brctl = 0;

	pci_read_config_byte(g_root, PCI_BRIDGE_CONTROL, &brctl);
	pr_info("p104x8: [revive] BRCTL=%04x -> SBR\n", brctl);
	pci_write_config_byte(g_root, PCI_BRIDGE_CONTROL, (u8)(brctl | 0x40));
	msleep(20);
	pci_write_config_byte(g_root, PCI_BRIDGE_CONTROL, brctl);
	msleep(150);

	if (pci_enable_device(g_gpu))
		pr_err("p104x8: [revive] pci_enable_device failed\n");
	pci_set_power_state(g_gpu, PCI_D0);
	msleep(50);

	pci_read_config_dword(g_gpu, PCI_BASE_ADDRESS_0, &barbase);
	if (barbase == 0 || barbase == 0xFFFFFFFFu) {
		barbase = 0xDE000000u;
		pci_write_config_dword(g_gpu, PCI_BASE_ADDRESS_0, barbase);
		pr_info("p104x8: [revive] BAR0 base restored -> %08x\n", barbase);
	}
	pci_read_config_dword(g_gpu, PCI_COMMAND, &cmd);
	pci_write_config_dword(g_gpu, PCI_COMMAND, cmd | 0x0006u);
	msleep(50);

	probe = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: [revive] BAR0=%08x CMD=%08x probe=%08x\n",
		barbase, cmd | 0x0006u, probe);

	if (probe == 0xFFFFFFFFu)
		return -EIO;
	return 0;
}

/* --- v7: маскировка декларации ширины ---------------------------------
 * EP LNKCAP в config space не пишется (RO), но он выводится чипом из
 * значения 0x8C040 (LINKCFG0): WIDTH[31:28] + SPEED[19:18].
 *   заводское 0x20089000 -> LNKCAP 0x3c41 (max speed=1, max width=x4)
 *   наше     0x40089000 -> LNKCAP 0x3c82 (max speed=2, max width=x8)
 * Чтобы RM init прошёл, перед bind маскируем чип обратно в x4/Gen1,
 * НЕ трогая COMMIT (bit0) и не делая retrain: физическая ширина x8 на
 * линии при этом остаётся защёлкнутой.
 */
static int do_maskx4(u32 val)
{
	u32 v;

	if (!g_bar)
		return -ENODEV;

	v = readl(g_bar + OFF_LINKCFG0);
	pr_info("p104x8: LINKCFG0 %08x -> %08x (mask)\n", v, val);
	writel(val, g_bar + OFF_LINKCFG0);
	msleep(30);
	pr_info("p104x8: LINKCFG0 readback %08x\n", readl(g_bar + OFF_LINKCFG0));
	dump_state("mask");
	return 0;
}

static ssize_t action_store(struct device *dev, struct device_attribute *attr,
			     const char *buf, size_t n)
{
	char cmd[32];
	size_t l = min(n, sizeof(cmd) - 1);

	memcpy(cmd, buf, l);
	cmd[l] = 0;
	strim(cmd);

	if (!strcmp(cmd, "predeclare"))
		do_predeclare();
	else if (!strcmp(cmd, "declare"))
		do_declare();
	else if (!strcmp(cmd, "pr5full"))
		do_pr5full();
	else if (!strcmp(cmd, "pr5exact"))
		do_pr5exact();
	else if (!strcmp(cmd, "gen2exact"))
		do_gen2exact();
	else if (!strcmp(cmd, "gen2live"))
		do_gen2live();
	else if (!strcmp(cmd, "x8live"))
		do_x8live();
	else if (!strcmp(cmd, "poweron"))
		do_poweron();
	else if (!strcmp(cmd, "dump2"))
		do_dump2();
	else if (!strcmp(cmd, "dump3"))
		do_dump3();
	else if (!strcmp(cmd, "retrain"))
		do_retrain();
	else if (!strcmp(cmd, "x8arm")) do_x8arm();
	else if (!strcmp(cmd, "x4down")) do_x4down();
	else if (!strcmp(cmd, "lnkctl2")) do_lnkctl2();
	else if (!strcmp(cmd, "x8full"))
		do_x8full();
	else if (!strcmp(cmd, "linkdisable"))
		do_linkdisable();
	else if (!strcmp(cmd, "p2width8"))
		do_p2width(0x40089000u);
	else if (!strcmp(cmd, "p2width16"))
		do_p2width(0x80089000u);
	else if (!strcmp(cmd, "p2width8_nosbr"))
		do_p2width_nosbr(0x40089000u);
	else if (!strcmp(cmd, "p2width16_nosbr"))
		do_p2width_nosbr(0x80089000u);
	else if (!strcmp(cmd, "p2width8_nogate"))
		do_p2width_nogate(0x40089000u);
	else if (!strcmp(cmd, "p2width16_nogate"))
		do_p2width_nogate(0x80089000u);
	else if (!strcmp(cmd, "p2width8_pck"))
	{
		g_pck_style = 1;
		do_p2width_nogate(0x40089000u);
	}
	else if (!strcmp(cmd, "p2width16_pck"))
	{
		g_pck_style = 1;
		do_p2width_nogate(0x80089000u);
	}
	else if (!strcmp(cmd, "p2width8_arm"))
	{
		/* Same as p2width8_nogate, but arm_write() is applied BEFORE the
		 * SBR so that the endpoint comes out of the restart with the
		 * x8-capable strap (0x8841C bit11, 0x8872C=6 LTSSM, 0x8B980,
		 * 0x88150|0x180).  Without it the card advertises x8 but never
		 * completes lane training/equalisation, and the NVIDIA RM refuses
		 * the device with "RmInitAdapter failed (0x24:0x72:1603)".
		 * The working x8 Gen2 recipe (p2width8_nogate / gen2live /
		 * retrain) is NOT modified - this is a separate command. */
		g_use_arm = 1;
		do_p2width_nogate(0x40089000u);
		g_use_arm = 0;
	}
	else if (!strcmp(cmd, "p2width16_arm"))
	{
		g_use_arm = 1;
		do_p2width_nogate(0x80089000u);
		g_use_arm = 0;
	}
	else if (!strcmp(cmd, "p2width4_arm"))
	{
		/* Control experiment: same recipe + arm strap, but width x4.
		 * If RM init succeeds here and fails at x8, the RM simply cannot
		 * digest an 8-lane P104 - which makes the driver patch
		 * (re-apply the unlock after rm_init_adapter) the only path. */
		g_use_arm = 1;
		do_p2width_nogate(0x20089000u);
		g_use_arm = 0;
	}
	else if (!strcmp(cmd, "min8"))
		do_recipe_min(0x40089000u, 0);
	else if (!strcmp(cmd, "min8g2"))
		do_recipe_min(0x40089000u, 1);
	else if (!strcmp(cmd, "min4"))
		do_recipe_min(0x20089000u, 0);
	else if (!strcmp(cmd, "min4g2"))
		do_recipe_min(0x20089000u, 1);
	else if (!strcmp(cmd, "decl8"))
		do_decl(0x40089000u, 0);
	else if (!strcmp(cmd, "decl8g2"))
		do_decl(0x40089000u, 1);
	else if (!strcmp(cmd, "decl4"))
		do_decl(0x20089000u, 0);
	else if (!strcmp(cmd, "decl4g2"))
		do_decl(0x20089000u, 1);
	else if (!strcmp(cmd, "sbr"))
		do_sbr_only();
	else if (!strcmp(cmd, "sb_revive"))
	{
		/* SBR + immediate BAR0/COMMAND restore, nothing else.  Used on a
		 * LIVE (nvidia-owned) card to see whether the endpoint re-scans
		 * its lane map (0x8C080) after a restart, and whether the card
		 * survives the restart at all. */
		int rc = revive_gpu();
		pr_info("p104x8: [sb_revive] rc=%d\n", rc);
		msleep(200);
		dump_state("sb-revive");
	}
	else if (!strncmp(cmd, "rbscan=", 7))
	{
		/* rbscan=<start_hex>,<count_hex> : read `count` dwords starting at
		 * `start` and print only the ones that are neither 0x00000000 nor
		 * the "unimplemented" signature 0xBADF5040.  Used to locate the
		 * real register map of the card (the BAR0 is mostly holes).
		 * NOTE: the kernel's %x/%lx parser REQUIRES the "0x" prefix,
		 * so the arguments are parsed with kstrtoul() instead. */
		char *a = cmd + 7, *b = NULL;
		unsigned long start = 0, count = 0;
		b = strchr(a, ',');
		if (!b) {
			pr_info("p104x8: rbscan: no comma\n");
		} else {
			*b = 0;
			if (kstrtoul(a, 16, &start) || kstrtoul(b + 1, 16, &count)) {
				pr_info("p104x8: rbscan: parse error\n");
			} else {
				unsigned long off;
				for (off = 0; off < count; off++) {
					u32 v = readl(g_bar + start + off * 4);
					if (v == 0x00000000u ||
					    v == 0xBADF5040u ||
					    v == 0xFFFFFFFFu ||
					    v == 0xBAD00200u)
						continue;
					pr_info("p104x8: scan[%08lx] = %08x\n",
						start + off * 4, v);
				}
				pr_info("p104x8: rbscan done\n");
			}
		}
	}
	else if (!strcmp(cmd, "maskx4"))
		do_maskx4(0x20089000u);
	else if (!strncmp(cmd, "w8c040=", 7)) {
		u32 val = (u32)simple_strtoul(cmd + 7, NULL, 16);
		pr_info("p104x8: w8c040 %s -> %08x\n", cmd + 7, val);
		do_maskx4(val);
	}
	else if (!strncmp(cmd, "rb=", 3)) {
		/* rb=<off_hex> : raw BAR0 dword read (debug) */
		if (g_bar) {
			u32 off = (u32)simple_strtoul(cmd + 3, NULL, 16);
			if (off < 0x90000)
				pr_info("p104x8: rb[%08x] = %08x\n", off, readl(g_bar + off));
		}
	}
	else if (!strncmp(cmd, "wb=", 3)) {
		/* wb=<off_hex>=<val_hex> : raw BAR0 dword write (debug) */
		char *eq = strchr(cmd + 3, '=');
		if (eq && g_bar) {
			u32 off = (u32)simple_strtoul(cmd + 3, NULL, 16);
			u32 val = (u32)simple_strtoul(eq + 1, NULL, 16);
			if (off < 0x90000) {
				u32 rb;
				pr_info("p104x8: wb[%08x] = %08x (was %08x)\n", off, val, readl(g_bar + off));
				writel(val, g_bar + off);
				msleep(20);
				rb = readl(g_bar + off);
				pr_info("p104x8: wb[%08x] readback %08x\n", off, rb);
			}
		}
	}
	else if (!strncmp(cmd, "w8c080=", 7)) {
		u32 val = (u32)simple_strtoul(cmd + 7, NULL, 16);
		if (g_bar) {
			pr_info("p104x8: w8c080 %s -> %08x\n", cmd + 7, val);
			writel(val, g_bar + OFF_LINKWID);
			msleep(20);
			pr_info("p104x8: 0x8C080 readback %08x\n", readl(g_bar + OFF_LINKWID));
		}
	}
	else if (!strcmp(cmd, "unmaskx8"))
		do_maskx4(0x40089000u);
	else if (!strcmp(cmd, "maskgen1"))
		do_maskx4(0x20081000u);
	else if (!strcmp(cmd, "maskx4gen1"))
		do_maskx4(0x20081000u);
	else if (!strcmp(cmd, "epinit"))
		do_epinit();
	else if (!strcmp(cmd, "read"))
		dump_state("read");
	else if (!strcmp(cmd, "revive"))
		revive_gpu();
	else if (!strcmp(cmd, "prep"))
		do_prep();
	else if (!strcmp(cmd, "restorecfg"))
		do_restorecfg();
	else {
		pr_err("p104x8: неизвестная команда '%s'\n", cmd);
		return -EINVAL;
	}
	return n;
}
static DEVICE_ATTR(action, 0200, NULL, action_store);

static struct class *p104x8_class;
static struct device *p104x8_dev;
static dev_t p104x8_devt;

static int __init p104x8_init(void)
{
	struct pci_dev *dev;
	u32 id = 0;
	int rc;

	dev = pci_get_domain_bus_and_slot(0, 0x01, 0x00);
	if (!dev) {
		pr_err("p104x8: 0000:01:00.0 не найден\n");
		return -ENODEV;
	}
	rc = pci_read_config_dword(dev, PCI_VENDOR_ID, &id);
	if (rc || id != 0x1B8710DEu) {
		pr_err("p104x8: vendor/device не 10de:1b87 (%08x)\n", id);
		pci_dev_put(dev);
		return -ENODEV;
	}
	pci_get_drvdata(dev);
	g_gpu = dev;

	rc = pci_enable_device(dev);
	if (rc) {
		pr_err("p104x8: pci_enable_device: %d\n", rc);
		goto err_put;
	}
	pci_set_power_state(dev, PCI_D0);
	rc = pci_set_power_state(dev, PCI_D0);
	pr_info("p104x8: power state -> %d\n", rc);

	g_bar = ioremap(pci_resource_start(dev, 0),
			min_t(resource_size_t, pci_resource_len(dev, 0), BAR0_MAP_LEN));
	if (!g_bar) {
		pr_err("p104x8: ioremap BAR0 не удался\n");
		goto err_disable;
	}

	g_root = pci_upstream_bridge(dev);
	pr_info("p104x8: GPU 0000:%02x:%02x.%x, BAR0=%llx, root=%02x:%02x.%x\n",
		dev->bus->number, dev->devfn >> 3, dev->devfn & 7,
		(unsigned long long)pci_resource_start(dev, 0),
		g_root ? g_root->bus->number : 0,
		g_root ? (g_root->devfn >> 3) : 0,
		g_root ? (g_root->devfn & 7) : 0);

	p104x8_class = class_create("p104x8");
	if (IS_ERR(p104x8_class)) {
		pr_err("p104x8: class_create failed\n");
		goto err_unmap;
	}
	p104x8_devt = MKDEV(0, 0);
	p104x8_dev = device_create(p104x8_class, NULL, p104x8_devt, NULL, "p104x8");
	if (IS_ERR(p104x8_dev)) {
		pr_err("p104x8: device_create failed\n");
		class_destroy(p104x8_class);
		goto err_unmap;
	}
	if (device_create_file(p104x8_dev, &dev_attr_action)) {
		pr_err("p104x8: device_create_file failed\n");
		device_destroy(p104x8_class, p104x8_devt);
		class_destroy(p104x8_class);
		goto err_unmap;
	}

	dump_state("init");
	return 0;

err_unmap:
	iounmap(g_bar);
	g_bar = NULL;
err_disable:
	pci_disable_device(dev);
err_put:
	pci_dev_put(dev);
	g_gpu = NULL;
	return -ENODEV;
}

static void __exit p104x8_exit(void)
{
	if (p104x8_dev) {
		device_remove_file(p104x8_dev, &dev_attr_action);
		device_destroy(p104x8_class, p104x8_devt);
		p104x8_dev = NULL;
	}
	if (p104x8_class) {
		class_destroy(p104x8_class);
		p104x8_class = NULL;
	}
	if (g_bar) {
		iounmap(g_bar);
		g_bar = NULL;
	}
	if (g_gpu) {
		pci_disable_device(g_gpu);
		pci_dev_put(g_gpu);
		g_gpu = NULL;
	}
}

module_init(p104x8_init);
module_exit(p104x8_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("P104-100 staged Gen2 x8 bring-up (root port Link Disable)");
