# QudsCode (`desktop/quds_code`) — محرر شيفرة أصيل 100% بلغة قدس

محرر شيفرة رسومي متكامل مكتوب **100% بلغة قدس الخالصة بدون سطر C واحد داخل التطبيق**، يعتمد فقط على حزمة [`packages/quds_ui`](../../packages/quds_ui) والمكتبة القياسية (`std/fs`, `std/env`, `std/time`).

## المزايا
- **متصفح ملفات حيّ (`Explorer`)** مبني مباشرة فوق `std/fs.list_dir()` مع تنقّل بين المجلدات وفتح الملفات في تبويبات متعددة.
- **تلوين شيفرة فوري (`Syntax Highlighting`)** لملفات `.quds` و `.c`/`.h` و `.toml` و `.md` مع خط أحادي العرض من النظام المستضيف (`DejaVu Sans Mono` على Linux و `Cascadia Mono`/`Consolas` على Windows) وتشكيل عربي كامل داخل التعليقات والنصوص.
- **تراجع وإعادة حقيقية (`Undo`/`Redo`)** مبنية على نوع مغلق `sealed EditOp` + `match` شامل و `List.insert()` / `List.removeAt()`.
- **بحث فوري (`Ctrl+F`)** مع تمييز كل التطابقات وخريطة مصغّرة (`Minimap`) تفاعلية.
- **دعم كامل لـ UTF-8 العربي والإنجليزي**، **الحافظة الحقيقية للنظام (`Ctrl+C`/`Ctrl+V`/`Ctrl+X`)**، و**تغيير حجم النافذة ديناميكياً**.
- **واجهة ثنائية اللغة (العربية / الإنجليزية)** مع **0 بايت تسريب ذاكرة** تحت `ASan/UBSan + --leak-check`.

## البناء والتشغيل بأمر واحد

```bash
# Linux
quds build --release
./quds_code --lang ar

# Windows x86_64 (بأمر واحد!)
quds build --release --target windows-x86_64
```
