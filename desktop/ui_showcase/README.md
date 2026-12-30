# Quds UI Showcase (`desktop/ui_showcase`)

تطبيق سطح مكتب ثنائي اللغة (العربية RTL / الإنجليزية LTR) مكتوب **100% بلغة قدس بدون أي ملف C في المشروع** — يعتمد مباشرة على حزمة [`packages/quds_ui`](../../packages/quds_ui) ويستعرض:

- التوريث التلقائي لمكتبات Linux (`X11 + FreeType + Fontconfig`) و Windows (`Win32 GDI`) من `quds.toml`.
- شرائح صفرية التخصيص `Slice<u8>` و `Slice<int>` بدون Heap.
- دوال UTF-8 الأصلية: `String.charSlice()` و `utf8_chr()`.
- عناصر واجهة تفاعلية (`card`, `button`, `progress_bar`).

## البناء والتشغيل

```bash
# Linux
quds build --release
./quds_ui_showcase --lang ar

# Windows x86_64 (بأمر واحد!)
quds build --release --target windows-x86_64
```
