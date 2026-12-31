# `quds_ui` — حزمة الواجهات الرسومية متعددة المنصات للغة قدس

حزمة قابلة لإعادة الاستخدام لبناء تطبيقات سطح مكتب ومحررات شيفرة أصيلة بلغة **قدس** دون كتابة أي كود C داخل التطبيق:

- **خطوط النظام المستضيف تلقائياً (واجهة + خط برمجي أحادي العرض)**: `Fontconfig + FreeType` (`DejaVu Sans` + `DejaVu Sans Mono`) على Linux، و `Win32 GDI` (`Segoe UI` + `Cascadia Mono`/`Consolas`) على Windows.
- **محرك نص عربي مدمج**: تشكيل سياقي كامل + ترتيب ثنائي الاتجاه (`BiDi`) + محاذاة يمين/يسار/وسط (`draw_text_right`, `draw_text_centered`) + قص آمن عبر `String.charSlice()`.
- **إدخال لوحة مفاتيح UTF-8 كامل (عربي/إنجليزي) + اختصارات `Ctrl`** (`poll_text()`, `poll_key()`, `key_ctrl()`, `key_shift()`).
- **حافظة النظام الحقيقية (`Clipboard`)**: `CF_UNICODETEXT` على Windows و `XA_CLIPBOARD` (`UTF8_STRING`) على Linux عبر `clipboard_get()` و `clipboard_set()`.
- **تغيير حجم النافذة ديناميكياً (`Resize`)**: إعادة تخصيص تلقائية لإطار الرسم (`WM_SIZE` / `ConfigureNotify`).
- **رسم شرائح بدون Heap**: `draw_indexed_sprite(..., pixels: Slice<u8>, palette: Slice<int>)` يعمل مباشرة مع `embed_bytes(...)`.
- **توريث تلقائي لإعدادات المنصة**: يكفي إضافة `quds_ui = { path = "../../packages/quds_ui" }` في `quds.toml` ليقوم مترجم قدس بربط مكتبات Linux أو Windows تلقائياً حسب `--target`.

## الاستخدام في `quds.toml`

```toml
[dependencies]
quds_ui = { path = "../../packages/quds_ui" }
```

## أوامر البناء

```bash
# Linux
quds build --release

# Windows x86_64 (بأمر واحد!)
quds build --release --target windows-x86_64
```
