# مصدر حزمة Microsoft Photos في Windows 11

## النسخة المحلية المتحقق منها

- المسار `original/latest/Microsoft.Windows.Photos_2608.1401.21.0_neutral_~_8wekyb3d8bbwe.msixbundle`
- خادم التنزيل `tlu.dl.delivery.mp.microsoft.com` عبر رابط HTTP صادر عن خدمة Windows Update. جُلبت البصمة المرجعية عبر HTTPS من كتالوج Microsoft.
- معرّف التحديث `31b23828-17b6-4f3d-abb4-e2814038a731`، المراجعة `1`.
- الحجم `914022229` بايت.
- تطابقت بصمة SHA-256 المحسوبة مع الكتالوج `31B7D8FFC49269B355B8E2ED4217F3283831E353B8C79941DE4E3DCD6BB33837`.
- أعاد `Get-AuthenticodeSignature` الحالة `Valid` للموقّع `Microsoft Corporation`.
- يؤكد `AppxMetadata/AppxBundleManifest.xml` اسم `Microsoft.Windows.Photos` والإصدار `2608.1401.21.0` لمعمارِيّتي `x64` و`ARM64`.

لم تُثبّت الحزمة أو تُشغّل. يستثني Git مجلد `original/` من التتبع.

## بيانات المتجر

يعرض [متجر Microsoft الأمريكي](https://apps.microsoft.com/detail/9wzdncrfjbh4?hl=en-US&gl=US) المنتج `9WZDNCRFJBH4` باسم **Windows Photo Viewer**. يؤكد [كتالوج Microsoft](https://displaycatalog.mp.microsoft.com/v7.0/products/9WZDNCRFJBH4?market=US&languages=en-US) أن الناشر **Microsoft Corporation** وأن معرّف عائلة الحزمة هو `Microsoft.Windows.Photos_8wekyb3d8bbwe`.

يدعم [WinGet](https://learn.microsoft.com/en-us/windows/package-manager/winget/download) تنزيل حزم المتجر وتبعياتها. يمكن طلب الحزمة دون ملف الترخيص للاستخدام دون اتصال بالأمر التالي.

```powershell
winget download --id 9WZDNCRFJBH4 --source msstore --skip-license
```

وفق [توثيق Microsoft](https://learn.microsoft.com/en-us/windows/package-manager/winget/download#download-without-license-file)، يتخطى `--skip-license` طلب ملف الترخيص والصلاحيات اللازمة لإنشائه. قد تظل مصادقة Microsoft Entra ID مطلوبة لتنزيل الحزمة نفسها.
