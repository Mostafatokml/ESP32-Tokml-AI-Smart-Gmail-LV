# TOKML AI SMART — ESP32-WROOM-32

مشروع مساعد ذكي على ESP32 DevKit V1 بذاكرة Flash 4MB ودون PSRAM.

## البنية

- `firmware/TOKML_AI_SMART_Firmware/TOKML_AI_SMART_Firmware.ino`: واجهة التحكم الكاملة وFirmware.
- `preview/index.html`: Demo Preview منشورة عبر GitHub Pages.
- `backend/`: Live AI Proxy آمن عبر WebSocket مع Gemini.
- `.github/workflows/compile.yml`: بناء Firmware وفحوصات Static/backend.
- `.github/workflows/pages.yml`: نشر معاينة GitHub Pages.
- `tests/check-project.js`: فحص واجهة وسلامة وظائف Live.

## توصيل العتاد

| المكون | الدبابيس |
|---|---|
| OLED SH1106 | SDA GPIO22، SCL GPIO23، 0x3C |
| INMP441 ميكروفون | I2S0 BCLK14، WS15، DATA13 |
| MAX98357A سماعة | I2S1 BCLK26، LRC25، DIN27، SD21 |
| LD2410C رادار | RX16، TX17، UART 256000 |
| Touch | GPIO32 |
| Boot button | GPIO0 |
| Status LED | GPIO2 |

ESP32-WROOM-32 يحتوي I2S0 وI2S1؛ الميكروفون الثاني معطّل ولا يجب تشغيله مع السماعة على I2S1.

## التشغيل

1. افتح الملف `.ino` في Arduino IDE أو استخدم Arduino CLI.
2. اختر `ESP32 Dev Module` وFlash 4MB، بدون PSRAM.
3. ثبّت `ESP32 Arduino Core 2.0.17` أو الإصدار المعتمد في workflow، ومكتبات:
   `ArduinoJson@6.21.5` و`WebSockets` و`U8g2`.
4. ارفع Firmware ثم اتصل بـWi-Fi:
   - SSID: `TOKML-AI-SETUP`
   - Password: `tokml1234`
   - عنوان الإعداد: `192.168.4.1`
5. سجل الدخول بالاسم وكلمة المرور الافتراضيين المدمجين في Firmware، ثم غيّرهما قبل النشر.

بيانات Wi-Fi تحفظ في Preferences/SPIFFS، وواجهة الجهاز تستعرض Wi-Fi وحالة الرادار والـHeap من API الحقيقي.

## Live AI بدون مفتاح في الجهاز

لا تدخل `GEMINI_API_KEY` في Firmware أو واجهة المتصفح.

1. انشر مجلد `backend/` على Node 18+.
2. ضع السر في بيئة الخادم:
   ```bash
   GEMINI_API_KEY=مفتاحك_السري npm start
   ```
3. افتح إعدادات Gemini Live في واجهة الجهاز وأدخل رابط الخادم مثل `https://live.example.com` في `رابط Backend Proxy`.
4. اضغط بدء المكالمة. تظهر حالة `متصل` فقط بعد نجاح مصافحة WebSocket وبناء جلسة Live حقيقية.

الخادم يصدر جلسة مؤقتة مدتها خمسة دقائق ويستبدل جلسة استخدام. لا يعرض المفتاح للعميل.

### حدود تنفيذ ESP32

- هذه النسخة تنشئ اتصال WebSocket إلى Backend وتستقبل الحالة والردود؛ لا يدّعي أن الميكروفون أو بث PCM يعمل ما لم يجرب I2S فعليًا.
- WebSocket Secure يحتاج شهادة وDNS صالحين على الجهاز.
- مزود Gemini/Realtime المباشر يتطلب اعتمادًا سحابيًا لا يمكن توفيره بلا حساب ومفتاح لدى المالك.
- صفحة GitHub Pages لا تُعد خادمًا Live ولا تعرض جهازًا حقيقيًا افتراضيًا.

## الاختبارات

- Arduino compilation: في GitHub Actions عند push وPull Request.
- JavaScript: تحليل `node --check` للـscript المدمج.
- API: فحص تسجيل المسارات في Firmware.
- Live backend: HTTP health/session safety tests.
- الجهاز وWi-Fi والحساسات والصوت: تحتاج لوحة فعلية؛ غير منفذة في GitHub-hosted runner.

## الأمان

- لا تحفظ مفاتيح مزودي Live داخل Firmware أو المتصفح أو Git.
- API تعود إلى جلسة HttpOnly، وWebSocket يتحقق من المصادقة.
- استبدل بيانات الدخول الافتراضية قبل تشغيل الشبكة فعليًا.
- استخدم HTTPS و`GEMINI_API_KEY` كسر خادم فقط.
