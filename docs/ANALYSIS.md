# تحليل عارض الصور على Windows 11 لمعالجات Intel x64

الإصدار `Microsoft.Windows.Photos 2608.1401.21.0` من [الحزمة المتحقق منها](PACKAGE_SOURCE.md). المعالج المستهدف Intel Core i5 الجيل الحادي عشر. اقتصر الفحص على `Photos.App_2608.1401.21.0_x64.msix`. لم تُفك نسخة ARM64، ولم يُثبّت التطبيق أو يُشغّل أو يُعدّل.

## القرار المقترح

أوصي ببناء العارض المحلي كبرنامج مستقل لمعمارية x64. السبب أن العارض يربط وظائف أساسية، منها تحميل الواجهة والطباعة، بمكتبات الذكاء الاصطناعي والقياس عبر استيرادات عادية. حذف هذه المكتبات من النسخة الأصلية يعرّض التشغيل للفشل حتى لو أُزيلت أزرارها. وإخفاء الأزرار وحده يُبقي التبعيات ومسارات التنشيط الأخرى. لم نختبر حذف أي ملف.

كان WinUI 3 مرشحًا لمشابهة الأصل. بعد [قياس متطلبات التوزيع وفحص الاستيرادات](BENCHMARK_EVIDENCE.md) أصبحت التوصية للإصدار الأول Win32 وDirect2D وD3D11 وWIC. تحكم [خطة التنفيذ](IMPLEMENTATION_PLAN.md) و[مواصفات الواجهة](UI_SPECIFICATION.md) نطاق v1. يصف الجرد أدناه الأصل والخيارات التي دُرست.

## الهوية والتشغيل

| الفحص | النتيجة |
|---|---|
| الحزمة الداخلية | 438,273,871 بايت. بصمة SHA-256 `82fed2a0fa241c8228f5ab02ea79d1f71b5c66793ab25f7a3ec2ed0cf7827a98` |
| الجرد | 480 ملفًا مجموعها 552,627,699 بايت بعد الفك. طابقت بصمة كل ملف نظيره داخل MSIX |
| ملفات التنفيذ | ملف EXE واحد و47 DLL. جميعها PE بمعرّف آلة `0x8664` وحجم ترويسة CLR يساوي صفرًا. تظهر رموز C++ وواجهات WinRT. لا يمكن تعيين اللغة الأصلية لكل مكتبة من الترويسات |
| الواجهة | 85 ملف XBF منها 58 في Lightbox، و20 ملف WinMD. ملف WinMD يصف الواجهات، ووسم PE32 داخله لا يعني أن التطبيق يعمل بنمط x86 |
| النظام | `Windows.Desktop` بالحد الأدنى `10.0.22000.0` والحد المعلن للاختبار `10.0.26226.0` |
| الاعتماديات المعلنة | `Microsoft.WindowsAppRuntime.2 ≥ 2.3.1.0`، `Microsoft.VCLibs.140.00.UWPDesktop ≥ 14.0.33728.0`، `Microsoft.VCLibs.140.00 ≥ 14.0.33519.0`. هذه متطلبات الأصل |
| التنشيط | `Photos.exe`، نقطة الدخول `Windows.FullTrustApplication`، البروتوكولان `ms-photos` و`ms-wcrv`، وامتداد مستكشف الملفات `Photos.ShellExtension.dll` |
| الصلاحيات | `runFullTrust` و`smbios` و`systemAIModels`. لا يكفي فحص قائمة الصلاحيات وحده لنفي الاتصالات |

## مسار فتح الصورة

يبيّن الجدول الأدلة على كل مرحلة. الترتيب بعد المشغّل إعادة تركيب وظيفية من العقود والموارد، ولم يُسجّل تسلسل زمني حي. جميع عناوين RVA من بداية الوحدة المعنية.

| المرحلة | الدليل في النسخة المفحوصة | الدلالة |
|---|---|---|
| البدء | في `Photos.exe`، نقطة دخول PE عند `0x12D0`. فك Ghidra الدالة عند `0x1000` التي تحسب طول نص سطر الأوامر وتستدعي `Photos::App::AppRunner::Run` عند `0x1020` | المشغّل بحجم 11,264 بايت، وينقل التحكم إلى `Photos.App.Container.dll` |
| اختيار طريقة الفتح | في الحاوية، استدعاء `GetStorageFileFromProtocolActivatedEventArgsAsync` عند `0xC2DBE` و`0xC5F88` و`0xC65A8`. تظهر مسارات viewer وimageedit وslideshow وbing-visual-search وcopilot-imageedit | يجب مراعاة البروتوكولات وأوامر النظام إلى جانب الأزرار |
| إنشاء العارض | `AppxManifest.xml` يسجل `ViewerRootPage` و`MediaViewerPage` و`MediaStore` في Lightbox بالأسطر 604 و593 و614. يوجد `LoadActivatedFile` في عقد الصفحة | الاستيرادان العاديان من الحاوية إلى Lightbox يخصان أخطاء الوسائط. تسجيل WinRT وعقود الصفحة دليلان إضافيان على دور الواجهة |
| المجلد والتنقل | `StorageFileProvider.LoadIfRequired` و`FileCollectionFromQuery.FindStartIndexWithTimeoutAsync` و`GetFilesAsync`، وبدائل لقائمة مسارات صريحة | توجد مسارات للاستعلام والقوائم المباشرة. ترتيب الملفات والمهلة الفعلية يحتاجان اختبارًا |
| التخزين المؤقت | `MediaStore` يفصل المصغرات والصور المؤقتة والكاملة والفيديو. `ImageStoreMap` لديه MaxSize، و`ImageStoreRingBuffer` لديه AddD2DImage وGetD2DImage وInvalidate. `MediaItem` يعرض FullD2DImage وThumbnailImage | يتيح عرض معاينة أثناء تجهيز الصورة الكاملة. لا نعرف عدد العناصر المحفوظة ولا سياسة الإخلاء الفعلية |
| عرض الصورة | `MediaViewerPage.xbf` يشير إلى ContentView، و`ContentView.xbf` إلى MediaView2، و`MediaView2.xbf` إلى D2DImageControl وOcrControl | فصل طبقة العرض عن طبقة تحديد النص ممكن تصميميًا |
| فك الترميز | `ImageLib.D2DImage` يوفّر LoadFromFileAsync وLoadFromStreamAsync وOrientedPixelSize وواجهات HDR. في ImageLib استدعاء WICConvertBitmapSource عند `0xCDFE` وOpenColorProfileW عند `0x3E562` | يجب اختبار اتجاه EXIF والألوان والشفافية معًا. لا دليل على أن كل امتداد يمر بمسار WIC نفسه |
| الرسم | في `ImageLib.dll` تستدعي الدالة `D3D11CreateDevice` عند `0x2B52F` بمعامل ثانٍ 1، ثم عند فشل النتيجة تعيد المحاولة عند `0x2B59A` بالمعامل 5 | وفق [وسائط الدالة](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-d3d11createdevice) و[أنواع المشغّلات](https://learn.microsoft.com/en-us/windows/win32/api/d3dcommon/ne-d3dcommon-d3d_driver_type) يحاول المسار استخدام العتاد ثم WARP البرمجي. المعالج وحده لا يحدد المسار الذي سيُستخدم |
| التكبير والسحب | `MediaView2` يعلن IsSmoothZoomEnabled وCanPan وCanStepZoomIn وZoomMinPercentage. `D2DImageControl` يدعم SetEffectiveViewports | يلزم قياس درجات التكبير ومركزه واستجابة العجلة عمليًا |

## حدود فصل المكونات

رصد الجرد 6,623 مدخل استيراد عادي أو مؤجّل، تشمل مكتبات النظام وتكرار الدوال عبر الوحدات. بدءًا من Photos.exe وباتباع الاستيرادات العادية فقط وصلنا إلى 19 ملف تنفيذ محليًا بما فيها المشغّل. قد يضيف WinRT والتحميل الديناميكي ملفات أخرى. لا تعني هذه النتيجة أن جميع الوظائف تعمل عند فتح أول صورة.

| الميزة | القرار المقترح للنسخة المستقلة | السبب أو الخطر |
|---|---|---|
| العرض والتنقل والتكبير | الاحتفاظ | تعتمد على حالة الصفحة والمجموعة والكاش، ويمكن اختبارها محليًا |
| تحرير تقليدي | الاحتفاظ بالتدوير وتغيير الحجم والقص أولًا | `RotationService.TryRotateAsync` و`ResizeService.ResizeAsync` عقدان مستقلان. تظهر Crop وContrast وExposure وFlip في مكتبة المحرر التي تتشارك أيضًا واجهات AI |
| الذكاء الاصطناعي وOCR | الاستبعاد من الواجهة والتنشيط والتبعيات | 38 استيرادًا مباشرًا لخدمات AI في Lightbox. ستة نماذج مجموعها 371,204,817 بايت بعد الفك. [تقرير AI](AI.md) |
| معرض OneDrive | استبدال أمر المعرض بفتح المجلد المحلي | يوجد `LaunchPhotosGalleryAsync` ومسار لتشغيل تطبيق OneDrive الخارجي. في SettingsPage يظهر `DownloadFullPhotosAppButton`. لا نفترض أن الحزمة تحوي كل واجهات المعرض |
| الملفات السحابية | تجاوز العناصر غير المتاحة محليًا عند التصفح وإنشاء المصغرات | استيراد مؤجّل واستدعاء `CfHydratePlaceholder` عند Lightbox ‏`0x486735`. [توثيق Microsoft](https://learn.microsoft.com/en-us/windows/win32/api/cfapi/nf-cfapi-cfhydrateplaceholder) يشرح جلب نطاق بيانات إلى القرص. يمكن أن يخص مزودًا غير OneDrive |
| القياس والأنشطة | الاستبعاد، مع إبقاء تحذيرات الملفات والأخطاء المحلية الضرورية | 13 استيرادًا عاديًا من Photos.Telemetry، واستدعاء UserActivity.StartOrUpdate عند `0x1B7009` و`0x1B702A`. [تقرير الخصوصية](PRIVACY.md) |
| الخرائط والبحث المرئي | عرض بيانات EXIF محليًا دون الخرائط أو البحث الخارجي | خريطة Bing تعتمد على صفحة ويب. يُعلن WindowsActions.json أيضًا عن البحث المرئي والمحو وتمويه الخلفية |
| SVG | اختيار مسار محلي واختبار الملفات التي تشير إلى موارد بعيدة | إزالة WebView2 بلا بديل قد تؤثر في SVG. توجد رسائل عرض WebView2 خارج الشاشة في ImageLib واستدعاء `SetForceNativeFallback` عند Lightbox ‏`0x2278D1`. لا نعرف متى يُفعَّل |
| الإبقاء على عملية جاهزة | تعطيله مبدئيًا ثم قياس أثره | `WindowCoordinator.TryRequestSpareViewerProcess` و`IsBackgroundProcessEnabled` و`ms-photos:spareprocess-viewer` تدل على إمكانية التهيئة المسبقة، ولا تثبت بقاء عملية بعد الإغلاق |
| الفيديو وعرض الشرائح | فصل اختبارات الصور عن الفيديو والشرائح | توجد مسارات مستقلة ومؤشرات محتوى خارجي في Slideshow. يظل نطاقهما قرارًا للمرحلة التالية |

## مصادر الأدلة المحلية

- ملفات محلية داخل `analysis/` تشمل `inventory.csv` للجرد والبصمات و`modules.csv` لترويسات PE و`imports.csv` للاستيرادات وعناوين IAT و`winmd.csv` لعقود WinRT. الصفوف البالغ عددها 8,322 في ملف العقود تشمل المعرّفات وواجهات القراءة والكتابة، وليست دوال تنفيذ فريدة.
- مسارات الأدلة نسبية إلى `analysis/x64/`. ملفات التحليل محلية ومستثناة من Git. جرى الفحص عبر REA وGhidra وpefile وCapstone وقارئ System.Reflection.Metadata، مع قراءة XML وسلاسل XBF المضمّنة. تراكيب XBF قرائن على العناصر وليست قياسات لموضعها المرئي.
- جرد REA للحزمة `ev_c7f8104aff13d7508f37e1d81bb7e59610bc0e8f43c63c078a41705a1a5c06b8` ومعرّف الرسم `agm_d7513fdc96256e30607b78c8018a313d2da93b0da57d869fdb43af8e25e69c80`.
- بيانات Lightbox.winmd ‏`ev_31f24e93fe0328c884bce9be26d1c65e531a5e5bcfec7b7ce07a865917754352`.
- نظرة Ghidra على المشغّل `ev_89446f482844555be8e2daa1f9bf5d0401d2d6aae858ececd7b25ad3870e1273` وفك دالة التسليم `ev_4021aaa23aa0760dcbea4ce6f407b894e67c9cf2bfc6502cc4900165c9a503bd`.

[تفاصيل الواجهة وخطة القياس على الجهاز المستهدف](VIEWER_TESTS.md).
