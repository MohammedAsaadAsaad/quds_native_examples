# Quds File Explorer v2 — مستعرض ملفات ثنائي اللغة (العربية RTL / English LTR) بلغة قدس

تطبيق **مستعرض ملفات متكامل** مكتوب بلغة **قدس الأصيلة (Quds Native)** يعمل بنفس الواجهات والتصميم على **Windows 64-bit (Win32 API + GDI)** و **Linux 64-bit (X11 + POSIX)**، مع:
- **استخدام خطوط النظام المستضيف مباشرةً** (دون أي خط ثابت مدمج في الكود):
  - على **Windows**: `Segoe UI` / `DejaVu Sans` / `Tahoma` عبر Win32 GDI (`CreateDIBSection` + `CreateFontW` + `ExtTextOutW`) بملف تنفيذي مستقل يعتمد على مكتبات النظام الأساسية فقط.
  - على **Linux**: اكتشاف تلقائي لخط النظام العربي/اللاتيني عبر `Fontconfig` ورسمه بـ `FreeType` مع ذاكرة مؤقتة للأحرف (Glyph Cache).
- **تضمين الأصول وقت الترجمة عبر ميزة لغة قدس الأصيلة (`embed_bytes` و `embed_text`)**:
  - `assets/app_badge.bin` يُدمج عبر `embed_bytes("assets/app_badge.bin")` كمصفوفة ثابتة `[u8; 400]` في `.rodata`.
  - `assets/i18n_ar.txt` و `assets/i18n_en.txt` تُدمج عبر `embed_text(...)` لتبديل اللغة فورياً بين **العربية (RTL كامل)** و **الإنجليزية (LTR)** دون ملفات خارجية.
- **دعم كامل للعربية (`RTL`) وتشكيل الأحرف و `BiDi`**:
  - ربط الأحرف العربية السياقي + لام ألف (`لا لأ لإ لآ`) + معالجة النصوص المختلطة (عربي + أرقام + مسارات إنجليزية).
  - عكس تخطيط النوافذ تلقائياً في الوضع العربي (الشريط الجانبي يميناً، لوحة المعاينة يساراً، أعمدة الجدول والتبويبات ومسار العنوان من اليمين إلى اليسار).
  - دعم أسماء الملفات والمجلدات العربية ومعاينتها الحية على **Windows (Unicode Wide APIs)** و **Linux (UTF-8)**.

## اختصارات ومفاتيح سريعة
- زر **`العربية` / `English`** في شريط الأوامر (أو مفتاح `L`، أو متغير البيئة `QUDS_FE_LANG=ar`) للتبديل الفوري بين اللغتين.
- `/` للبحث الفوري، `F2` لإعادة التسمية، `F5` للتحديث، `Delete` للحذف، `Backspace` للمجلد الأعلى.

## البناء والتشغيل

### Linux x86_64 (X11 + Fontconfig + FreeType)

```bash
quds build --release
QUDS_FE_LANG=ar ./quds_explorer
```

### Windows x86_64 (Win32 API + GDI Host Fonts)

```bash
quds emit-c src/main.quds -o quds_explorer_v2.c
x86_64-w64-mingw32-gcc -std=c11 -O3 -fno-math-errno -DNDEBUG \
  -ffunction-sections -fdata-sections \
  -I"$QUDS_HOME/runtime" -Inative \
  quds_explorer_v2.c "$QUDS_HOME/runtime/quds_rt.c" native/fe_platform.c \
  -lgdi32 -luser32 -lshell32 -mwindows -Wl,--gc-sections -s \
  -o quds_explorer_win64.exe
```

## القياسات الفعلية (Release Build — v2)

| المقياس | Linux x86_64 (X11 + FreeType) | Windows x86_64 (`.exe` Win32 GDI) |
|---|---|---|
| **حجم الملف التنفيذي (مجرّد)** | **294.2 KB** (`301,264 B`) | **427.5 KB** (`437,760 B`) |
| **خط الواجهة** | خط النظام تلقائياً (`DejaVu Sans` عبر `Fontconfig/FreeType`) | خط النظام تلقائياً (`Segoe UI` / `DejaVu Sans` عبر Win32 GDI) |
| **استهلاك الرام (RAM RSS)** | **7.2 MB** (`7,388 KB`) | **25.0 MB** (شاملة طبقة Wine64) |
| **استهلاك المعالج (CPU%)** | **0.2% – 0.5%** | **0.2% – 0.5%** |
| **زمن الإقلاع حتى أول إطار** | **44 – 54 ms** | **150 – 175 ms** (تحت Wine64) |
| **فحص الذاكرة (`ASan/UBSan + leak-check`)** | **0 أخطاء / 0 تسريبات** في جميع الواجهات العربية الـ 3 | — |
