# QudsOS 0.2 — نظام تشغيل رسومي x86_64 متعدد المهام بلغة قدس الخالصة 100% (صفر ملفات C)

نظام تشغيل حقيقي 64-بت (**x86_64 Long Mode**) مكتوب **بالكامل بلغة قدس الأصيلة** بوضع `--freestanding` و `@noalloc` — **صفر ملفات `.c`، صفر ملفات `.h`، وصفر `libc`** — يُقلِع عبر **GRUB2 / Multiboot2** بواجهة رسومية كاملة `1024×768×32bpp` ومع **تعدد مهام استباقي حقيقي بالعتاد (Hardware Preemptive Multitasking @ 100 Hz)** ونظام ملفات **FAT32 دائم** ومُحمّل تطبيقات **ELF64** مستقل.

## بنية النواة والتطبيق (100% قدس خالصة)

1. **إقلاع x86_64 Long Mode (`native/boot.S` + `native/linker.ld`)**:
   - ترويسة `Multiboot2` (إطار `1024×768×32bpp`) + جداول صفحات 4-مستويات `4 GB` (صفحات `2 MB`) + انتقال 32-بت إلى 64-بت Long Mode + جسور حفظ السجلات للمقاطعات.
2. **سائق القرص الصلب ونظام الملفات (`src/ata_fat32.quds`) — 100% قدس**:
   - سائق `ATA PIO` كامل باستخدام `asm("inb/outb/inw/outw")` و `[u8; 512]` و `static var` بدون Heap.
   - نظام ملفات **FAT32 قياسي** (قراءة/كتابة/إنشاء/تحديث سلاسل Clusters/سرد الجذر) يعمل على أقراص حقيقية وافتراضية.
3. **طبقة العتاد والذاكرة والمجدوِل ومحمّل ELF64 والطرفية (`src/hw.quds`) — 100% قدس**:
   - قراءة اسم المعالج بـ `asm("cpuid")`, تحليل `Multiboot2` بـ `@packed`, مدير ذاكرة فيزيائية `PMM` لصفحات `4 KB`, جدول مقاطعات `IDT` بـ 256 بوابة و `lidt`, إعادة توجيه `8259 PIC`, مؤقت `100 Hz PIT`, سائق لوحة مفاتيح وفأرة `PS/2`.
   - مجدوِل دائري استباقي (`@export("sched_on_timer_tick")`) مع 5 مهام نواة حقيقية متزامنة في `src/workers.quds` (`16 KB` مكدس `@align(16)` لكل مهمة).
   - محمّل تنفيذيات `ELF64` (`0x00800000`) + بوابة نداءات نظام `int $0x80` (`@export("hw_syscall_dispatch")`) + مدير نوافذ عائم + طرفية أوامر تفاعلية.
4. **محرك الرسوميات والخطوط (`src/fb.quds` + `src/desktop.quds`) — 100% قدس**:
   - رسم مزدوج التخزين (Double-Buffered) مع `volatile_write` مباشرة على ذاكرة MMIO للشاشة.
   - 4 خطوط مضادة للتعرج مدمجة وقت الترجمة عبر `embed_bytes("assets/quds_fonts.bin")` بدون أي ملف ترويسة C.
5. **تطبيق المفكرة المستقل (`apps/notepad/`) — 100% قدس (صفر `.c`، صفر `.h`، صفر `.S`)**:
   - نقطة الدخول `_start` عبر `@naked @section(".text.entry") @export("_start")` ونداءات `int $0x80` عبر `asm(...)` في `src/os_sys.quds` -> ملف تنفيذي مستقل `/apps/notepad.elf` بحجم **18 KB فقط**.

## البناء وتوليد ملف `.iso` والتشغيل في QEMU

```bash
# 1) بناء تطبيق المفكرة المستقل (/apps/notepad.elf @ 0x00800000)
(cd apps/notepad && quds build --no-cache)

# 2) بناء نواة قدس الخالصة (/boot/quds_os.elf @ 0x00100000)
quds build --no-cache

# 3) تجهيز صورة ISO قابلة للإقلاع
mkdir -p iso/boot iso/apps
cp quds_os.elf iso/boot/quds_os.elf
cp apps/notepad/notepad.elf iso/apps/notepad.elf
grub-mkrescue -o quds_os.iso iso

# 4) إنشاء قرص صلب افتراضي FAT32 بحجم 32 MB
dd if=/dev/zero of=quds_disk.img bs=1M count=32
mformat -F -i quds_disk.img -v QUDSOS_DISK ::

# 5) الإقلاع في QEMU x86_64
qemu-system-x86_64 \
  -drive file=quds_disk.img,format=raw,if=ide,index=0 \
  -drive file=quds_os.iso,media=cdrom,if=ide,index=2 \
  -boot d -m 256M -vga std -serial stdio
```
