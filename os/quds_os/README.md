# QudsOS 0.3 — نظام تشغيل رسومي x86_64 هجين (BIOS + UEFI) بلغة قدس الخالصة 100% (صفر ملفات C)

نظام تشغيل حقيقي 64-بت (**x86_64 Long Mode**) مكتوب **بالكامل بلغة قدس الأصيلة** بوضع `--freestanding` و `@noalloc` — **صفر ملفات `.c`، صفر ملفات `.h`، وصفر `libc`** — يُقلِع عبر **GRUB2 / Multiboot2** في وضعي **Legacy BIOS** و **UEFI (OVMF)** معاً، ويدعم بطاقات العرض **32bpp و 24bpp (Cirrus VGA) و 16bpp (RGB565)** مع **تعدد مهام استباقي حقيقي بالعتاد (100 Hz)** ونظام ملفات **FAT32 دائم** (أو RamFS تلقائي بدون قرص) ومُحمّل تطبيقات **ELF64** مستقل.

## بنية النواة والتطبيق (100% قدس خالصة)

1. **إقلاع هجين BIOS + UEFI (`native/boot.S` + `native/linker.ld` + `iso/boot/grub/grub.cfg`)**:
   - ترويسة `Multiboot2` + `insmod all_video` وسلسلة `gfxpayload` لدعم **Legacy BIOS VBE** و **UEFI GOP** معاً.
   - جداول صفحات 4-مستويات `4 GB` (صفحات `2 MB`) + انتقال 32-بت إلى 64-بت Long Mode + جسور حفظ السجلات للمقاطعات.
2. **سائق القرص الصلب ونظام الملفات (`src/ata_fat32.quds`) — 100% قدس**:
   - سائق `ATA PIO` كامل باستخدام `asm("inb/outb/inw/outw")` و `[u8; 512]` و `static var` بدون Heap.
   - نظام ملفات **FAT32 قياسي** يعمل على أقراص IDE/ATA حقيقية وافتراضية، مع تحوّل تلقائي إلى **RamFS** إذا أُقلِع من الـ ISO وحده.
3. **طبقة العتاد والذاكرة والمجدوِل ومحمّل ELF64 والطرفية (`src/hw.quds`) — 100% قدس**:
   - قراءة اسم المعالج بـ `asm("cpuid")`، تحليل `Multiboot2` بـ `@packed`، مدير ذاكرة فيزيائية `PMM` لصفحات `4 KB`، جدول مقاطعات `IDT`، إعادة توجيه `8259 PIC`، مؤقت `100 Hz PIT`، وسائق لوحة مفاتيح وفأرة `PS/2` محصّن لمحاكيات UEFI و Bochs.
   - مجدوِل دائري استباقي (`@export("sched_on_timer_tick")`) مع 5 مهام نواة حقيقية متزامنة في `src/workers.quds`.
   - محمّل تنفيذيات `ELF64` (`0x00800000`) + بوابة نداءات نظام `int $0x80` + طرفية أوامر تفاعلية.
4. **محرك الرسوميات متعدد العمق (`src/fb.quds` + `src/desktop.quds`) — 100% قدس**:
   - دعم كامل لـ **32bpp (std/vmware/virtio/UEFI GOP)** و **24bpp مضغوط (Cirrus VGA)** و **16bpp (RGB565)**.
   - 4 خطوط مضادة للتعرج مدمجة عبر `embed_bytes("assets/quds_fonts.bin")`.
5. **تطبيق المفكرة المستقل (`apps/notepad/`) — 100% قدس**:
   - ملف تنفيذي مستقل `/apps/notepad.elf` بحجم **18 KB فقط**.

## التشغيل على محاكيات أندرويد الحقيقية

1. **Vectras VM (الموصى به على أندرويد — QEMU 64-bit كامل):**
   - اختر المعمارية: `x86_64`، المعالج: `qemu64` (أو `max`)، الرام: `256 MB`، الشاشة: `std` أو `cirrus` أو `virtio`، الإقلاع: `CD-ROM` وحدّد `quds_os_v0.3.iso` (يعمل بوضع BIOS أو UEFI).
2. **Limbo PC Emulator (نسخة x86):**
   - اختر المعمارية: `x64`، نوع الجهاز: `pc`، المعالج: `qemu64` (مهم: ليس `qemu32`!)، الرام: `256 MB`، كرت الشاشة: `std` أو `cirrus`، وأضف `quds_os_v0.3.iso` في خانة `CDROM` واجعل `Boot from Device = CDROM`.
3. **Termux + QEMU على أندرويد:**
   ```bash
   pkg install x11-repo && pkg install qemu-system-x86-64-headless
   qemu-system-x86_64 -cdrom quds_os_v0.3.iso -m 256M -vga std -vnc :0
   # ثم افتح أي تطبيق VNC Viewer على 127.0.0.1:5900
   ```

## البناء وتوليد ملف `.iso` الهجين

```bash
(cd apps/notepad && quds build --no-cache)
quds build --no-cache
cp quds_os.elf iso/boot/quds_os.elf
cp apps/notepad/notepad.elf iso/apps/notepad.elf
grub-mkrescue -o releases/quds_os_v0.3.iso iso
```

