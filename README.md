# أمثلة قدس الأصيلة (`quds_native_examples`)

مجموعة تطبيقات ومكتبات عملية مبنية بـ **مترجم قدس الأصيل (Quds Native)** — تُترجم مباشرةً إلى ملفات تنفيذية سريعة وصغيرة الحجم مع تفعيل **Tree Shaking** وإدارة الحزم عبر `quds.toml`، وبدون أي اعتماد على أطر ضخمة.

## التصنيفات

### 🧠 أنظمة التشغيل (`os/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`os/quds_os`](os/quds_os) | **QudsOS 0.2** — نظام تشغيل رسومي حقيقي **x86_64 Long Mode** مكتوب **100% بلغة قدس الخالصة (`--freestanding`، صفر ملفات `.c`/`.h`، صفر `libc`)**: سائق `ATA PIO` + نظام ملفات `FAT32` دائم، مدير ذاكرة `PMM`، جدول مقاطعات `IDT`، تعدد مهام استباقي `100 Hz PIT`، رسوميات `1024×768` بخطوط مدمجة `embed_bytes`، بوابة `int $0x80`، ومُحمّل تطبيقات `ELF64` | **113 KB** (`quds_os.elf`) / **5.1 MB** (`ISO`) |
| [`os/quds_os/apps/notepad`](os/quds_os/apps/notepad) | **تطبيق المفكرة المستقل (`notepad.elf`)** — ملف تنفيذي منفصل عن النواة يُحمّل على `0x00800000`، مكتوب **100% بلغة قدس الخالصة (صفر `.c`، صفر `.h`، صفر `.S`)** باستخدام `@naked _start` و `asm("int $0x80")` و `@noalloc` + `static var` + `[T; N]` | **18 KB** (`.bss` = صفر بايت على القرص) |

### 🖥️ أدوات النظام (`system/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`system/task_manager`](system/task_manager) | **مدير المهام (Quds Task Manager)** — تطبيق رسومي متكامل بـ 6 تبويبات مبني فوق `quds_gfx_linux` (Adwaita) و `quds_gfx_windows` (Windows 11 Fluent) الخالصتين بلغة قدس (0 سطر C في الحزم الرسومية) | **203 KB** (Linux) / **462 KB** (Win64) |

### 🎨 تطبيقات سطح المكتب (`desktop/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`desktop/quds_3d_studio`](desktop/quds_3d_studio) | **ستوديو قدس ثلاثي الأبعاد (Quds 3D Studio)** — محرك **OpenGL 3.3 Core PBR** بالبطاقة الرسومية (**100% قدس خالصة — 0 ملف `.c`/`.h`**) يحمّل `libGL.so.1` / `opengl32.dll` ديناميكياً عبر `std/dynlib` و `static var CFn` مع تظليل GGX PBR وسماء شفقية و `25,138` مثلث/إطار | **99 KB** (Linux) / **201 KB** (Win64) |
| [`desktop/notepad`](desktop/notepad) | **مفكرة قدس (Quds Notepad)** — محرر نصوص متعدد التبويبات (**100% قدس خالصة — 0 سطر C في التطبيق والحزم الرسومية**) يدعم العربية والبحث الفوري والتكبير والوضعين الداكن والفاتح فوق `quds_gfx_linux` و `quds_gfx_windows` | **99 KB** (Linux) / **203 KB** (Win64) |
| [`desktop/gui_studio`](desktop/gui_studio) | **ستوديو قدس الرسومي (Quds GUI Studio)** — لوحة رسم متجهي بـ SDF ومكوّنات أصلية (**100% قدس خالصة — 0 سطر C في التطبيق والحزم الرسومية**) تتكيّف تلقائياً مع GNOME Adwaita على Linux و Windows 11 Fluent على Windows | **95 KB** (Linux) / **200 KB** (Win64) |
| [`desktop/quds_code`](desktop/quds_code) | **محرر الشيفرة (QudsCode IDE)** — محرر شيفرة رسومي متكامل **100% بلغة قدس (0 سطر C في التطبيق)** مع متصفح ملفات `std/fs`، تلوين شيفرة فوري، خط أحادي العرض من النظام، تراجع/إعادة عبر `sealed EditOp`، بحث فوري، خريطة مصغّرة، حافظة النظام، وتغيير حجم ديناميكي | **159 KB** (Linux) / **243 KB** (Win64) |
| [`desktop/file_explorer`](desktop/file_explorer) | **مستعرض الملفات (Quds File Explorer)** — مستعرض ملفات ثنائي اللغة (عربي RTL / إنجليزي LTR) بخطوط النظام المستضيف، أصول مدمجة عبر `embed_bytes`/`embed_text`، شرائح `Slice<u8>`، وبناء متعدد المنصات بأمر واحد | **~295 KB** (Linux) / **~429 KB** (Win64) |
| [`desktop/ui_showcase`](desktop/ui_showcase) | **استعراض حزمة `quds_ui`** — تطبيق ثنائي اللغة مكتوب **100% بلغة قدس بدون أي ملف C** يعتمد على حزمة `packages/quds_ui` ويترجم لـ Linux و Windows بأمر واحد | **55 KB** (Linux) / **148 KB** (Win64) |

### 🌐 الشبكات والخوادم (`network/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`network/http_server`](network/http_server) | **خادم HTTP/1.1 متعدد الخيوط** مبني فوق `std/net` و `std/json` وحزمة `quds_kit` مع Tree Shaking تلقائي | **47 KB** |

### ⚡ أدوات سطر الأوامر (`cli/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`cli/quds_db_bench`](cli/quds_db_bench) | **مُختبِر وقياس أداء `QudsDB`** — اختبار ضغط متعدد الخيوط (4 خيوط OS عبر `task_group` و`Mutex.lock/unlock`)، استرداد أعطال WAL، وضغط البيانات فوق حزمة `packages/quds_db` (**100% قدس، 0 سطر C**) | **102 KB** (Linux) / **191 KB** (Win64) |
| [`cli/cli_analyzer`](cli/cli_analyzer) | **محلل ملفات سريع** يستورد حزمة `quds_kit` ويبرهن حذف الكود غير المستخدم بالكامل عبر Tree Shaking | **27 KB** |

### 📱 تطبيقات الهواتف المحمولة (`mobile/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`mobile/quds_android_demo`](mobile/quds_android_demo) | **قدس أندرويد ثلاثي الأبعاد (Quds 3D APK)** — تطبيق أندرويد أصيل **100% بلغة قدس الخالصة** (`NativeActivity` + `EGL 1.4` + `OpenGL ES 3.0` PBR + لمس `ALooper` + صفر ملفات `.c`/`.h` + `hasCode="false"` بلا أي `.dex`)؛ يضم مكتبتي `arm64-v8a` و `x86_64` بمحاذاة `16 KB` وتوقيع `APK v2/v3` | **98 KB** (`arm64-v8a`) / **99 KB** (`x86_64`) / **237 KB** (`APK` موقّع) |

### 🌍 تطبيقات الويب (`web/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`web/quds_wasm_demo`](web/quds_wasm_demo) | **قدس ويب ثلاثي الأبعاد (WebAssembly + WebGL 2.0)** — نفس المشهد وتظليلات `GLSL ES 3.00` المشتركة مع Android مُترجمة بـ `quds build --target wasm32 --release` إلى ملف `.wasm` واحد بدون أي SDK ضخم مع استهلاك ذاكرة `256 KB` فقط | **25.7 KB** (`quds_wasm_demo.wasm`) |

### 📦 الحزم المشتركة (`packages/`)
| الحزمة | الوصف |
|---|---|
| [`packages/quds_wasm`](packages/quds_wasm) | **حزمة الويب و WebGL 2.0 لـ WebAssembly (100% قدس خالصة — 0 ملف `.c`/`.h`)** — ربط مباشر لاستيرادات WebGL 2.0 (`env.wgl_*`) بواجهة مطابقة لـ `quds_android/gles3` |
| [`packages/quds_android`](packages/quds_android) | **حزمة أندرويد الأصلية (100% قدس خالصة — 0 ملف `.c`/`.h`)** — ربط مباشر لـ `ANativeActivity` و `EGL 1.4` و `OpenGL ES 3.0` و `ALooper`/`AInputQueue` (اللمس) و `liblog` (`logcat`) وخيط رسم مستقل `pthread` |
| [`packages/quds_3d`](packages/quds_3d) | **محرك ثلاثي الأبعاد OpenGL 3.3 Core PBR (100% قدس خالصة — 0 ملف `.c`/`.h`)** — رياضيات 3D (`Vec3`/`Mat4`)، مولّد مجسمات إجرائي، جدول دوال GPU محمّل ديناميكياً (`static var CFn`)، وتظليل GLSL مدمج عبر `embed_text` |
| [`packages/quds_3d_linux`](packages/quds_3d_linux) و [`packages/quds_3d_windows`](packages/quds_3d_windows) | **مزوّدا سياق OpenGL الأصيلان لـ Linux (X11+GLX) و Windows (Win32+WGL)** — 100% قدس خالصة تحمّل `libGL.so.1` و `opengl32.dll` وقت التشغيل عبر `std/dynlib` بدون ربط ثابت بـ `-lGL` أو `-lopengl32` |
| [`packages/quds_gfx_linux`](packages/quds_gfx_linux) | **حزمة الرسوميات والواجهات الأصلية لـ Linux (100% قدس خالصة — 0 ملف `.c`/`.h`)** — استدعاء مباشر لـ X11 و FreeType2 و Fontconfig عبر `extern "C"` بدون ترويسات + `union XEvent` + تشكيل عربي/BiDi + رسوم SDF + مكوّنات **GNOME Adwaita** بواجهة `quds_gfx` الموحّدة |
| [`packages/quds_gfx_windows`](packages/quds_gfx_windows) | **حزمة الرسوميات والواجهات الأصلية لـ Windows (100% قدس خالصة — 0 ملف `.c`/`.h`)** — استدعاء مباشر لـ Win32 و DWM و GDI عبر `extern "C" callconv "stdcall"` + `CFn` (`fn_ptr(wnd_proc)`) + `toUtf16()` + تشكيل عربي/BiDi + رسوم SDF + مكوّنات **Windows 11 Fluent** بنفس واجهة `quds_gfx` الموحّدة 100% |
| [`packages/quds_db`](packages/quds_db) | محرك قاعدة بيانات مدمجة **100% بلغة قدس (0 سطر C)** بصفحات ثنائية (`4096 B`)، سجل معاملات `WAL` مع تحقق `CRC32` بدون Heap (`@noalloc`)، استرداد أعطال، ضغط ذري (`checkpoint`)، وأمان خيوط عبر `Mutex.lock/unlock` |
| [`packages/quds_ui`](packages/quds_ui) | حزمة واجهات رسومية متعددة المنصات (X11/FreeType + Win32/GDI + خطوط النظام + تشكيل عربي/BiDi + عناصر Fluent Dark) مع توريث تلقائي لمكتبات المنصة عبر `[target.linux]` و `[target.windows]` |
| [`packages/quds_kit`](packages/quds_kit) | حزمة قابلة لإعادة الاستخدام (`hash`, `http`, `text`) توضّح نظام الوحدات (`use ... as ...`) والتصدير الصريح (`public`) |

## التشغيل السريع

```bash
# مثال 1: بناء تطبيق رسومي خالص بلغة قدس لـ Linux و Windows بأمر واحد
cd desktop/ui_showcase
quds build --release
quds build --release --target windows-x86_64

# مثال 2: بناء مستعرض الملفات لـ Linux و Windows بأمر واحد
cd desktop/file_explorer
quds build --release
quds build --release --target windows-x86_64
```

> راجع ملف `README.md` داخل كل مثال للتفاصيل الكاملة وأوامر البناء على Linux و Windows و QEMU.
