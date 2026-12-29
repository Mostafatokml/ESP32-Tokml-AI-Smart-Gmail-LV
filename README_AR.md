# TOKML AI SMART — ESP32-WROOM-32

مشروع ESP32 DevKit V1 / ESP32-WROOM-32، فلاش 4MB، دون PSRAM.

## الملفات
- `firmware/TOKML_AI_SMART_Firmware/TOKML_AI_SMART_Firmware.ino`: مصدر Firmware.
- `preview/index.html`: صفحة حالة المشروع وحدود الاختبار.
- `.github/workflows/compile.yml`: بناء آلي عبر Arduino CLI.

## البناء
لوحة Arduino IDE: ESP32 Dev Module، فلاش 4MB.
المكتبات: ESP32 Arduino Core 2.0.17، ArduinoJson 6.21.5، WebSockets، U8g2.
GitHub Actions يبدأ البناء عند كل push أو Pull Request.

## حالة Live AI — مهم
الاتصال المباشر **غير منفذ في نسخة المصدر الحالية**: `LiveAiManager::loop()` فارغ و`prepareConnection()` يعيد خطأ أن realtime adapter غير مطبق. كما أن `startHomeLive()` في الواجهة يغير حالة العرض فقط ولا ينشئ جلسة حقيقية.

يمكن أن يعمل ESP32 دون أن يكتب المستخدم مفتاح API على الجهاز، لكن ذلك يتطلب خادماً وسيطاً حقيقياً. الخادم يحتاج اعتماد مزود Live محفوظاً كـ secret في بيئة الخادم، ثم يصدر جلسة/رمزاً مؤقتاً للجهاز. لا يمكن تشغيل خدمة Gemini Live سحابية بلا اعتماد على أي خادم، ولا توجد في هذا المستودع حالياً خدمة وسيطة منشورة أو إعداداتها. لن نعرض حالة «متصل» قبل نجاح اتصال فعلي.

## حدود الاختبار
- GitHub Actions يختبر ترجمة firmware فقط.
- صفحة المعاينة ليست محاكي ESP32 حقيقياً؛ لا تختبر GPIO أو I2S أو Wi-Fi الفعلي.
- اختبار الميكروفون INMP441 والسماعة MAX98357A وLD2410C وOLED يحتاج لوحة ومكونات فعلية.
- لا تعتبر البرنامج جاهزاً للتشغيل حتى ينجح workflow وتجري تجربة على اللوحة.

## الأمان
بيانات الدخول الافتراضية موجودة في المصدر بناءً على طلب مالك المشروع. المستودع عام؛ أي شخص يستطيع قراءة هذه البيانات. لا تضع مفاتيح API حقيقية أو أسرار خادم في Git.
