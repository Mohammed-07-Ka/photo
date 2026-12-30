# قياسات عملية ومراجع مقارنة Win32 وWinUI 3

## ما قِيس محليًا

الجهاز Intel Core i5-1135G7 مع 16,917,073,920 بايت من الذاكرة المرئية للنظام، Windows 10 IoT Enterprise LTSC 2021 ‏21H2، البنية 19044.7943. أظهر جرد الحزم تسجيل `Microsoft.WindowsAppRuntime.2` بالإصدار `2.7.2.0` لمعمارية x64 بالفعل. لم يُثبّت أي مكوّن أثناء القياس.

فُحص [أرشيف التوزيع الرسمي 2.7.2](https://aka.ms/windowsappsdk/2.7/2.7.2/Microsoft.WindowsAppRuntime.Redist.2.7.zip) من [صفحة Microsoft](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/downloads) بقراءة مجلد `MSIX/win10-x64/` وجمع أطوال الملفات داخل كل MSIX. ‏MiB يساوي 1,048,576 بايت.

| العنصر | بايت MSIX | مجموع بايت الملفات الداخلية |
|---|---:|---:|
| Framework | 50,488,827 | 125,937,002 |
| DDLM | 105,266 | 192,940 |
| Main | 85,715 | 157,106 |
| Singleton | 164,520 | 322,242 |
| مجموع العناصر الأربعة | 50,844,328 (48.49 MiB) | 126,609,290 (120.74 MiB) |

حجم Framework وحده 48.15 MiB محزّمًا و120.10 MiB بعد الفك. لا يحتاج كل تطبيق العناصر الأربعة بالضرورة. ليست هذه قياسات RAM أو المساحة الفعلية التي يحجزها المثبّت أو حجم تطبيق مستقل. يعلن Framework حدًا أدنى `10.0.17763.0`، بينما تفرض حزمة Photos الأصلية `10.0.22000.0` بنفسها.

داخل Framework يشغل `onnxruntime.dll` و`DirectML.dll` معًا 42,280,160 بايت. أظهر فحص جدولي PE العادي والمؤجّل أن `Microsoft.ui.xaml.dll` يستورد مباشرة `EventRegister` و`EventWriteTransfer` و`TraceEvent` ودوال من `urlmon.dll` منها `CreateURLMonikerEx`. يستورد `Microsoft.WindowsAppRuntime.dll` أيضًا دالتي تسجيل وكتابة أحداث. وجود الاستيراد لا يثبت إرسالًا أو تحميل نموذج. هذه النتائج تخص الإصدار المفحوص، وتكفي لرفض هذه التبعيات غير النظامية وفق [سياسة v1](IMPLEMENTATION_PLAN.md).

فُحصت بالمقابل نسخ x64 الموجودة مسبقًا في System32 من `d2d1.dll` و`d3d11.dll` و`dxgi.dll` و`WindowsCodecs.dll`. مجموعها 11,483,152 بايت، ولا تُشحن مع العارض. اختلاف حدود القياس يمنع حساب نسبة بين حجم هذه الملفات وحجم Framework. على هذا الجهاز قد تكون تكلفة تنزيل Runtime مشترك متوافق صفرًا أيضًا.

بصمة SHA-256 للأرشيف `695b4ac9dae06173f032ed2a217ff92c86da6855441778c7d69db1bb781adb5d` ولحزمة Framework الداخلية `4ff1580cb977007b4b55c636efbccf4ade7da5e94c0ec7e0f267d16d2ce0f092`. أُجري القياس على الأرشيف المحلي المستثنى من Git. لا تحتاج إعادة بناء العارض إلى هذا الأرشيف.

## حدود القياسات المنشورة

لم أجد اختبارًا منشورًا يقارن نافذتين متكافئتين من Win32 التقليدي وWinUI 3 باستخدام C++/WinRT على الجهاز نفسه ويقيس الذاكرة والإقلاع والحجم. الأرقام الآتية من تجارب منفصلة، ولا يمكن حساب فرق الأداء بين الإطارين منها.

## الذاكرة

- **WinUI 3** — في [بلاغ عام 2023](https://github.com/microsoft/microsoft-ui-xaml/issues/8736) شغّل المطوّر قالب C++ فارغًا دون حزمة على Windows 10 22H2 وWindows App SDK 1.3.2. أشار تعليق إلى قراءة تتجاوز 45 MiB في «إدارة المهام». لم يحدّد صاحب البلاغ العداد أو إعداد البناء.
- **Win32** — قاس [صاحب التجربة](https://peterino.com/Making%20little%20apps%20on%20windows.html) الذاكرة الخاصة الملتزم بها في نافذة C++ تستخدم سياق رسوميات. سجّل 15.61 MiB مع Direct3D 11 و28.12 MiB مع OpenGL. لا يعطي الاختبار قياسًا لنافذة Win32 خالية من سياق الرسوميات.

تفرّق [Microsoft](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex2) بين الذاكرة الخاصة الملتزم بها `PrivateUsage` والذاكرة الخاصة المقيمة في RAM‏ `PrivateWorkingSetSize`. يجب مقارنة العداد نفسه بعد فترة خمول موحّدة.

## الإقلاع والحجم

- **الإقلاع** — سجّل [فريق WinUI في مايو 2026](https://github.com/microsoft/microsoft-ui-xaml/discussions/11096) انخفاضًا قدره 25% في الوقت داخل كود WinUI أثناء تشغيل «مستكشف الملفات». لا يشمل الرقم كامل زمن الإقلاع أو مقارنة مع Win32. توصي [Microsoft](https://learn.microsoft.com/en-us/windows/apps/develop/performance/app-startup-performance) بقياس نسخة Release حتى أول إطار يقبل التفاعل، مع فصل التشغيل البارد عن الدافئ.
- **التوزيع** — توضح [Microsoft](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/deploy-overview) أثر مشاركة صفحات الكود بين التطبيقات. يتطلب النشر الذاتي ملفات إضافية، وقد يزيد الذاكرة ووقت التحميل مقارنة بنشر WinUI المشترك. لا يجوز تطبيق تلك المقارنة مباشرةً على Win32.
