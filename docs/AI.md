# الذكاء الاصطناعي والتعرّف الضوئي على النصوص

**النتيجة** يرتبط العارض مباشرة بمكتبات الذكاء الاصطناعي حتى على أجهزة Intel. حذف المكتبات قد يمنع تحميل العارض. أما ملفات النماذج فتشغل **67.17% من حجم محتويات حزمة x64 بعد الفك**. هذه نسبة تخزين، ولا تقيس استهلاك الذاكرة أو وقت الإقلاع.

المرجع هو `Photos.App_2608.1401.21.0_x64.msix` ببصمة SHA-256 `82fed2a0fa241c8228f5ab02ea79d1f71b5c66793ab25f7a3ec2ed0cf7827a98`. جميع المسارات أدناه نسبية إلى `analysis/x64/`. فحص ساكن باستخدام `pefile` و`Capstone` وجرد ZIP. عناوين RVA تنسب إلى بداية صورة المكتبة المحمّلة، وإزاحات الملفات تنسب إلى أول بايت على القرص. لم يُشغّل التطبيق.

## الاعتماديات

| المستورد | المكتبة التي يستوردها | النوع وعدد المداخل | إزاحة واصف الاستيراد في الملف |
|---|---|---|---|
| `Photos.exe` | `Photos.App.Container.dll` | عادي، 1 | `0x1AC4` |
| `Photos.App.Container.dll` | `Lightbox.dll` | عادي، 2 | `0x187878` |
| `Lightbox.dll` | `Photos.AIServices.CppWinRT.dll` | عادي، 38 | `0x9450F8` |
| `Lightbox.dll` | `Photos.AIUtils.dll` | عادي، 1 لوضع علامة مائية | `0x945008` |
| `Photos.AIServices.CppWinRT.dll` | `Photos.AIUtils.dll` | عادي، 8 | `0xFB46C` |
| `Lightbox.dll` | `Photos.Ocr.dll` | مؤجّل، 3 تشخيصية | `0x943EBC` |
| `Photos.Controls.Ocr.dll` | `Photos.Ocr.dll` | مؤجّل، 32 | `0x6CECC` |
| `Photos.Ocr.dll` | `oneocr.dll` | مؤجّل، 19 | `0x44044` |
| `oneocr.dll` | `onnxruntime.dll` | عادي، 1 | `0x264033C` |

الاستيراد المؤجّل يتيح تأخير تحميل المكتبة إلى حين طلب دالة منها. لا يحدد الجدول توقيت أول طلب أو ما إذا كان سيحدث تلقائيًا.

## مسارات التنفيذ المحتملة

طُوبقت تعليمات `call` في قسم الكود مع عناوين جدول الاستيراد IAT، وتحقّق الفحص من وقوعها ضمن نطاقات دوال مسجلة في جدول الاستثناءات PE. الأسماء مختصرة من الرموز المستوردة. لا يثبت وجود تعليمة استدعاء أن المستخدم وصل إليها.

| المكتبة | الدالة المستوردة | RVA للتعليمة | RVA لمدخل IAT |
|---|---|---|---|
| `Lightbox.dll` | `CreateAIService` | `0xAF8C8` | `0x5D6758` |
| `Lightbox.dll` | `CreateImageUpscaleService` | `0xAFA88` | `0x5D6760` |
| `Lightbox.dll` | `DownloadPackageAsync` | `0x479BDC` | `0x5D6708` |
| `Lightbox.dll` | `PerformBackgroundSegmentationAsync` | `0x4801B5` | `0x5D6698` |
| `Lightbox.dll` | `PerformMagicEraseWithMaskAsync` | `0x481478` | `0x5D66A8` |
| `Photos.Controls.Ocr.dll` | `ScanBitmapAsync` | `0x4802E` | `0x890C0` |
| `Photos.AIServices.CppWinRT.dll` | `IsDeviceIntel` | `0xBD0D` | `0xB6408` |
| `Photos.AIServices.CppWinRT.dll` | `IsNPUAvailable` | `0xBD9D` | `0xB63E8` |

**المحرر.** يظهر اسم واجهة `IEditorAIMagicEraseHost` في `Lightbox.dll` عند إزاحة `0xADD5D3` وداخل `Photos.Controls.ImageEditing.dll` عند `0x779588`. ويظهر `DownloadModelAsync` في `Photos.ImageEditing.winmd` عند `0x1C2B`. تتوافق هذه الأسماء مع الفصل بين واجهة المحرر والخدمات التي يوفّرها العارض. لا تكفي لتعيين جميع المسارات الشرطية.

**النصوص.** يحتوي `Lightbox/BottomBar.xbf` على `OcrButton` عند `0x820` و`Lightbox/MediaView2.xbf` على `OcrControl` عند `0x446` و`Lightbox/MediaViewerContextMenu.xbf` على `OcrSearchInWebMenuFlyoutItem` عند `0xFE2`. داخل `Photos.Ocr.dll` يظهر اسم `oneocr.onemodel` عند `0x35D80`. وجود عنصر للبحث عبر الويب لا يثبت إرسال الصور أو النصوص تلقائيًا.

**العتاد.** يتضمن `Photos.Experimentation.winmd` أسماء `EditHVCSuperResolutionIsEnabledIntel` عند `0xE5E` و`ViewerOcr_IsEnabled` عند `0xF8D` و`ViewerOcr_SearchInWeb_IsEnabled` عند `0xFA1`. لا تثبت هذه الأسماء تفعيل أي ميزة على معالج i5 الجيل الحادي عشر. لا يصح افتراض أن غياب NPU يعطّل كل مسارات الذكاء الاصطناعي.

**الشبكة والقياس.** توجد سلسلة `apsaiservices-a0fqcjc6bzbhgdcd.b02.azurefd.net` ضمن عنوان HTTPS في `Photos.AIServices.CppWinRT.dll` عند `0xC48F0` واسم `LogAIModelPreloadStartEvent` في `Photos.Telemetry.winmd` عند `0x8C7C`. لم يُرصد اتصال فعلي أو تحميل استباقي أو إرسال بيانات. يلزم اختبار تشغيل مستقل لمعرفة متى تحدث هذه العمليات.

## حجم ملفات النماذج

| الملف | بايت بعد الفك |
|---|---:|
| `lama.onnxe` | 204,901,604 |
| `oneocr.onemodel` | 58,446,000 |
| `mononormal.quant.onnxe` | 40,275,185 |
| `inseg_enc.onnxe` | 28,016,204 |
| `seg.onnxe` | 23,070,428 |
| `inseg_dec.onnxe` | 16,495,396 |
| **المجموع** | **371,204,817** |

مجموع أحجام مدخلاتها المضغوطة 366,080,933 بايت. مجموع محتويات الحزمة بعد الفك 552,627,699 بايت. لم تُحتسب مكتبات التشغيل أو أي نماذج قد تُنزّل لاحقًا. لا تضمن هذه الأرقام حجم التطبيق المستقل بعد بنائه.

## أثر النتائج على المرحلة اللاحقة

في التنفيذ المستقل، تُفصل وظائف العرض والقص والتدوير عن واجهات النماذج وOCR والبحث عبر الإنترنت. ينبغي اختبار فتح صورة محلية ثم تكبيرها وتدويرها وقص نسخة منها دون شبكة، مع مراقبة تحميل المكتبات وقراءة النماذج وعمليات الاتصال. لم يُغيّر الفحص ملفات Microsoft أو يختبر الأداء.
