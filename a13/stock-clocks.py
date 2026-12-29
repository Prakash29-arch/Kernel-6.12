#!/usr/bin/env python3
"""Turn the overclock off. Run from the kernel root before building."""
import re
if "stock clocks" in open("drivers/soc/samsung/cal-if/vclk.c").read():
    raise SystemExit(print("Stock clocks already applied"))

def edit(path, old, new, count):
    text = open(path).read()
    text, n = re.subn(old, new, text, flags=re.S)
    if n != count:
        raise SystemExit(f"{path}: expected {count} match(es) for {old!r}, found {n}")
    open(path, "w").write(text)

# CPU: keep the limits from the phone's firmware (no raise to 2210 MHz)
edit("drivers/soc/samsung/cal-if/vclk.c",
     r"if \(vclk->max_freq >= CPU_MAX_KHZ\)", "if (CPU_MAX_KHZ) /* stock clocks */", 1)

# CPU and GPU tables: drop the A13 overrides so Samsung's s5e3830.dtsi applies
edit("arch/arm64/boot/dts/exynos/exynos850-a13.dts",
     r"\t/\*\n\t \* All cores go up to 2210 MHz.*?gpu_max_clock_limit = <1196000>;\n\t\};\n\n", "", 1)

# Obey upper speed limits again (the overclock build ignores them)
ufcc = "drivers/soc/samsung/exynos-ufcc.c"
edit(ufcc, r"/\*\n \* The performance service in the vendor partition.*?\n\}\n\n(?=static ssize_t cpufreq_max_limit_show)", "", 1)
for name, kind in (("cpufreq_max_limit", "PM_QOS_MAX_LIMIT"),
                   ("over_limit", "PM_QOS_OVER_LIMIT"),
                   ("little_max_limit", "PM_QOS_LITTLE_MAX_LIMIT")):
    edit(ufcc,
         rf"(static ssize_t {name}_store\([^)]*\)\n\{{\n)\treturn ufc_refuse_max_limit\(buf, count\);\n",
         rf'\1\tint input;\n\n\tif (!sscanf(buf, "%8d", &input))\n\t\treturn -EINVAL;\n\n'
         rf"\tufc_update_request(USERSPACE, {kind}, input);\n\n\treturn count;\n", 1)
print("Stock clocks applied")
