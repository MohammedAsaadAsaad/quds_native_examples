# أمثلة قدس الأصيلة (`quds_native_examples`)

مجموعة تطبيقات ومكتبات عملية مبنية بـ **مترجم قدس الأصيل (Quds Native)** — تُترجم مباشرةً إلى ملفات تنفيذية سريعة وصغيرة الحجم مع تفعيل **Tree Shaking** وإدارة الحزم عبر `quds.toml`، وبدون أي اعتماد على أطر ضخمة.

## التصنيفات

### 🧠 أنظمة التشغيل (`os/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`os/quds_os`](os/quds_os) | **QudsOS 0.1** — نظام تشغيل رسومي حقيقي **x86_64 Long Mode** (`--freestanding`، صفر `libc`) مع **تعدد مهام استباقي عتادي `100 Hz PIT`**، واجهة `1024×768×32bpp`، سائق قرص `ATA PIO` ونظام ملفات `FAT32` دائم، بوابة استدعاءات نظام `int $0x80`، ومُحمّل تطبيقات `ELF64` مستقل | **~90 KB** (`quds_os.elf`) |
| [`os/quds_os/apps/notepad`](os/quds_os/apps/notepad) | **تطبيق المفكرة المستقل (`notepad.elf`)** — ملف تنفيذي منفصل عن النواة يُحمّل على `0x00800000`، بمحرك تحرير نصوص متعدد الأسطر مكتوب **100% بلغة قدس الخالصة (`@noalloc` + `static var` + `[T; N]`)** | **18.7 KB** (`.bss` = صفر بايت على القرص) |

### 🖥️ أدوات النظام (`system/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`system/task_manager`](system/task_manager) | **مدير المهام (Quds Task Manager)** — تطبيق رسومي متكامل بـ 6 تبويبات (العمليات، الأداء مع رسوم 60 ثانية حية، سجل التطبيقات، تطبيقات البدء، المستخدمون، التفاصيل) يعمل على Linux و Windows | **179 KB** (Linux) / **358 KB** (Win64) |

### 🎨 تطبيقات سطح المكتب (`desktop/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`desktop/file_explorer`](desktop/file_explorer) | **مستعرض الملفات (Quds File Explorer)** — مستعرض ملفات كامل بواجهة متعددة التبويبات، مسار تفاعلي (`Breadcrumb`)، بحث فوري، 3 طرق عرض (`Details` / `Large Icons` / `This PC`)، لوحة معاينة نصية و `Hex` حية، وعمليات ملفات حقيقية على Windows و Linux | **242 KB** (Linux) / **370 KB** (Win64) |
| [`desktop/gui_studio`](desktop/gui_studio) | **Quds Studio GUI** — تطبيق رسومي متعدد المنصات يعمل مباشرة على X11 و Win32 GDI و Cocoa بدون أي SDK خارجي | **55 KB** (Linux) / **138 KB** (Win64) |

### 🌐 الشبكات والخوادم (`network/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`network/http_server`](network/http_server) | **خادم HTTP/1.1 متعدد الخيوط** مبني فوق `std/net` و `std/json` وحزمة `quds_kit` مع Tree Shaking تلقائي | **47 KB** |

### ⚡ أدوات سطر الأوامر (`cli/`)
| التطبيق | الوصف | الحجم التنفيذي |
|---|---|---|
| [`cli/cli_analyzer`](cli/cli_analyzer) | **محلل ملفات سريع** يستورد حزمة `quds_kit` ويبرهن حذف الكود غير المستخدم بالكامل عبر Tree Shaking | **27 KB** |

### 📦 الحزم المشتركة (`packages/`)
| الحزمة | الوصف |
|---|---|
| [`packages/quds_kit`](packages/quds_kit) | حزمة قابلة لإعادة الاستخدام (`hash`, `http`, `text`) توضّح نظام الوحدات (`use ... as ...`) والتصدير الصريح (`pub`) |

## التشغيل السريع

```bash
# مثال 1: بناء وتشغيل مدير المهام
cd system/task_manager
quds build --release
./quds_taskmgr

# مثال 2: بناء وتشغيل أداة سطر الأوامر مع الحزمة المحلية
cd cli/cli_analyzer
quds build --release
./quds_scan README.md
```

> راجع ملف `README.md` داخل كل مثال للتفاصيل الكاملة وأوامر البناء على Linux و Windows و QEMU.
