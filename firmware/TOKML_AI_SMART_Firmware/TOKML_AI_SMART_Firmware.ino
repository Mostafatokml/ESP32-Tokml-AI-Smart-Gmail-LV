/*
  ============================================================
  TOKML AI SMART - COMPLETE ESP32 FIRMWARE
  Version: 3.0.3
  Board: ESP32 DevKit V1
  Chip: ESP32-WROOM-32
  Flash: 4MB
  PSRAM: Not required
  ============================================================

  PART 1 OF 6
  Includes / Hardware / Constants / Data Structures
  ============================================================
*/

// ============================================================
// 1. LIBRARIES
// ============================================================

/*
  FIXED BUILD v3.0.2 - see README_AR.md for the full fix list.
  Key repairs: missing WakeWordConfig, WebServerMgr authentication,
  unclosed WebServerMgr::begin(), broken WebSocket auth branch, I2S
  port documentation, ChatManager missing "model" field + duplicated
  user message, HomeManager DELETE compile error, provider-index
  reset in begin(), stale global sensorData/systemStatus,
  STATE_HAPPY label.
  Login: username/password only (no API token in the UI).
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WebSocketsClient.h>

#include <Preferences.h>
#include <FS.h>
#include <SPIFFS.h>

#include <ArduinoJson.h>

#include <Wire.h>
#include <U8g2lib.h>

#include <HardwareSerial.h>
#include <driver/i2s.h>

#include <esp_system.h>
#include <esp_timer.h>
#include <esp_random.h>
#include <functional>

#include <math.h>
#include <time.h>
#include <algorithm>
#include <vector>


// ============================================================
// 2. FIRMWARE INFORMATION
// ============================================================

#define TOKML_DEVICE_NAME       "TOKML AI SMART"
#define TOKML_FIRMWARE_VERSION  "3.0.3"
#define TOKML_DEVICE_ID         "TOKML-ESP32"

#define TOKML_BOARD             "ESP32-WROOM-32"
#define TOKML_FLASH_SIZE        4194304UL

#define TOKML_NO_PSRAM          1


// ============================================================
// 3. NETWORK CONFIGURATION
// ============================================================

#define WIFI_AP_SSID            "TOKML-AI-SETUP"
#define WIFI_AP_PASSWORD        "tokml1234"

#define WIFI_AP_IP              IPAddress(192, 168, 4, 1)
#define WIFI_AP_GATEWAY         IPAddress(192, 168, 4, 1)
#define WIFI_AP_SUBNET          IPAddress(255, 255, 255, 0)

#define HTTP_PORT               80
#define WEBSOCKET_PORT          81

#define WEBSOCKET_PATH          "/ws"

#define WIFI_CONNECT_TIMEOUT    20000
#define WIFI_RECONNECT_INTERVAL 10000

#define WIFI_MAX_RETRIES        10


// ============================================================
// 4. HARDWARE PIN CONFIGURATION
// ============================================================

// OLED SH1106

#define OLED_SDA_PIN            22
#define OLED_SCL_PIN            23
#define OLED_ADDRESS            0x3C

#define OLED_WIDTH              128
#define OLED_HEIGHT             64


// I2S MICROPHONE 0

#define MIC1_I2S_PORT           I2S_NUM_0

#define MIC1_BCLK_PIN           14
#define MIC1_WS_PIN             15
#define MIC1_DATA_PIN           13


// I2S MICROPHONE 1 (SECOND MICROPHONE - RESERVED / DISABLED IN v3.0.2)
//
// IMPORTANT HARDWARE LIMIT: ESP32-WROOM-32 has only TWO I2S peripherals
// (I2S_NUM_0 and I2S_NUM_1). This firmware already uses both:
//   - MIC1 (INMP441)  -> I2S_NUM_0, pins 14 / 15 / 13
//   - Speaker MAX98357A -> I2S_NUM_1, pins 26 / 25 / 27
// The original defines also assigned MIC2 to I2S_NUM_1 with the SAME
// clock pins (26/25) as the speaker, which would collide if a second
// i2s_driver_install() were ever attempted. MIC2 is therefore kept here
// only as reserved wiring documentation and is NOT installed by
// AudioManager. To use a second microphone you must time-share I2S_NUM_1
// (reconfigure sample-rate/pins between record and playback) - see README.

#define MIC2_ENABLED            0

#define MIC2_I2S_PORT           I2S_NUM_1

#define MIC2_BCLK_PIN           26
#define MIC2_WS_PIN             25
#define MIC2_DATA_PIN           33


// MAX98357A SPEAKER

#define SPEAKER_I2S_PORT        I2S_NUM_1

#define SPEAKER_BCLK_PIN        26
#define SPEAKER_LRC_PIN         25
#define SPEAKER_DIN_PIN         27

#define SPEAKER_SD_PIN          21


// LD2410C RADAR SENSOR

#define LD2410_RX_PIN           16
#define LD2410_TX_PIN           17

#define LD2410_BAUD             256000


// TOUCH SENSOR

#define TOUCH_PIN               32


// ESP32 BOOT BUTTON

#define BOOT_BUTTON_PIN         0


// STATUS LED

#define STATUS_LED_PIN          2


// ============================================================
// 5. AUDIO CONFIGURATION
// ============================================================

#define MIC_SAMPLE_RATE         16000
#define MIC_BITS_PER_SAMPLE     16

#define MIC_CHANNELS            1

#define SPEAKER_SAMPLE_RATE     24000
#define SPEAKER_BITS_PER_SAMPLE 16

#define SPEAKER_CHANNELS        1

#define AUDIO_BUFFER_SIZE       1024

#define AUDIO_READ_TIMEOUT      100

#define AUDIO_MAX_VOLUME        100
#define AUDIO_DEFAULT_VOLUME    75

#define AUDIO_MIN_VOLUME        0

#define AUDIO_VAD_THRESHOLD     450

#define AUDIO_SILENCE_TIMEOUT   1200

#define AUDIO_MAX_RECORD_TIME   30000


// ============================================================
// 6. DEVICE LIMITS
// ============================================================

#define MAX_CHAT_PROVIDERS      32
#define MAX_LIVE_PROVIDERS      16
#define MAX_SERVERS             16
#define MAX_WAKE_WORDS          16

#define MAX_CHAT_HISTORY        30
#define MAX_CHAT_MESSAGE_SIZE   2048

#define MAX_PROVIDER_NAME       64
#define MAX_PROVIDER_URL        256
#define MAX_API_KEY_SIZE        512

#define MAX_SERVER_NAME         64

#define MAX_WIFI_SSID_SIZE      64
#define MAX_WIFI_PASSWORD_SIZE  128

#define MAX_SYSTEM_PROMPT       4096

#define MAX_JSON_DOCUMENT_SIZE  12288


// ============================================================
// 7. FILESYSTEM CONFIGURATION
// ============================================================

#define SETTINGS_FILE           "/settings.json"

#define CHAT_PROVIDERS_FILE     "/chat_providers.json"

#define LIVE_PROVIDERS_FILE     "/live_providers.json"

#define SERVERS_FILE            "/servers.json"

#define WAKE_WORDS_FILE         "/wake_words.json"

#define LOG_FILE                "/system.log"


// ============================================================
// 8. PREFERENCES CONFIGURATION
// ============================================================

#define PREFERENCES_NAMESPACE   "tokml"

#define PREF_BOOT_COUNT         "bootCount"

#define PREF_DEVICE_SETTINGS    "deviceSettings"

#define PREF_WIFI_SETTINGS      "wifiSettings"

#define PREF_FIRST_BOOT         "firstBoot"


// ============================================================
// 9. TIMING CONFIGURATION
// ============================================================

#define DISPLAY_UPDATE_INTERVAL 250

#define SENSOR_UPDATE_INTERVAL  100

#define SYSTEM_UPDATE_INTERVAL  1000

#define HEARTBEAT_INTERVAL      5000

#define WAKE_TIMEOUT            30000

#define TOUCH_DEBOUNCE          300

#define BUTTON_DEBOUNCE         250

#define RADAR_TIMEOUT           3000


// ============================================================
// 10. SECURITY CONFIGURATION
// ============================================================

// Web login credentials (username + password, no API token in the UI).
// CHANGE THESE before any real deployment - they are compiled into the
// firmware image and visible to anyone who extracts the .bin file.
#define WEB_USERNAME            "admin"
#define WEB_PASSWORD            "Tokml 291805"

// WebSocket authenticated-client tracking slots (library default max is 5).
#define WS_AUTH_SLOTS           8


// ============================================================
// 11. ENUMS
// ============================================================

enum RobotState {

    STATE_BOOTING = 0,

    STATE_SETUP,

    STATE_IDLE,

    STATE_LISTENING,

    STATE_WAKE_DETECTED,

    STATE_PROCESSING,

    STATE_THINKING,

    STATE_SPEAKING,

    STATE_SLEEPING,

    STATE_ERROR,

    STATE_OFFLINE,

    STATE_HAPPY

};


enum ConnectionState {

    CONNECTION_DISCONNECTED = 0,

    CONNECTION_CONNECTING,

    CONNECTION_CONNECTED,

    CONNECTION_ERROR
};


enum AiProviderType {

    PROVIDER_OPENAI = 0,

    PROVIDER_GEMINI,

    PROVIDER_GROQ,

    PROVIDER_ANTHROPIC,

    PROVIDER_OLLAMA,

    PROVIDER_CUSTOM,

    PROVIDER_OTHER
};


enum AudioState {

    AUDIO_STOPPED = 0,

    AUDIO_RECORDING,

    AUDIO_PLAYING,

    AUDIO_PROCESSING,

    AUDIO_ERROR
};


enum MessageRole {

    ROLE_SYSTEM = 0,

    ROLE_USER,

    ROLE_ASSISTANT,

    ROLE_TOOL
};


enum DevicePermission {

    PERMISSION_NONE       = 0,

    PERMISSION_CHAT       = 1 << 0,

    PERMISSION_AUDIO      = 1 << 1,

    PERMISSION_HOME       = 1 << 2,

    PERMISSION_NETWORK    = 1 << 3,

    PERMISSION_TOOLS      = 1 << 4,

    PERMISSION_ADMIN      = 1 << 5
};


// ============================================================
// 12. WIFI SETTINGS
// ============================================================

struct WifiSettings {

    String ssid = "";

    String password = "";

    bool enabled = true;

    bool autoConnect = true;

    bool useStaticIP = false;

    String ipAddress = "";

    String gateway = "";

    String subnet = "";

    String dns1 = "";

    String dns2 = "";

    bool apEnabled = true;

    String apSSID = WIFI_AP_SSID;

    String apPassword = WIFI_AP_PASSWORD;

};


// ============================================================
// 13. PERSONALITY SETTINGS
// ============================================================

struct PersonalitySettings {

    String name = "TOKML";

    String description = "TOKML AI Smart Assistant";

    String language = "ar";

    String systemPrompt = "";

    String wakeWord = "TOKML";

    bool usePersonality = true;

    bool friendlyMode = true;

    bool allowHumor = true;

    bool conciseResponses = false;

    float temperature = 0.7;

    // UI voice preference (browser TTS): "female"/"male" + preset id.
    String voiceGender = "female";

    String voicePreset = "female-1";

    String eyeColor = "#67e8f9";

    String lightColor = "#a78bfa";

    String mouthShape = "smile";

};


// ============================================================
// 14. AUDIO SETTINGS
// ============================================================

struct AudioSettings {

    bool microphoneEnabled = true;

    bool speakerEnabled = true;

    bool voiceActivationEnabled = true;

    bool wakeWordEnabled = true;

    bool voiceResponseEnabled = true;

    bool noiseReductionEnabled = true;

    bool vadEnabled = true;

    uint8_t volume = AUDIO_DEFAULT_VOLUME;

    uint8_t microphoneGain = 50;

    uint16_t vadThreshold = AUDIO_VAD_THRESHOLD;

    uint32_t microphoneSampleRate = MIC_SAMPLE_RATE;

    uint32_t speakerSampleRate = SPEAKER_SAMPLE_RATE;

    uint32_t silenceTimeout = AUDIO_SILENCE_TIMEOUT;

    // Inactivity duration before the robot enters sleep mode.
    // Default required by the product specification: 30 seconds.
    uint32_t sleepTimeout = WAKE_TIMEOUT;

};


// ============================================================
// 15. CHAT PROVIDER
// ============================================================

struct ChatProvider {

    String id = "";

    String name = "";

    String provider = "custom";

    String model = "";

    String baseUrl = "";

    String apiKey = "";

    String organization = "";

    bool enabled = false;

    bool isDefault = false;

    bool supportsStreaming = false;

    bool supportsTools = false;

    uint16_t timeout = 30000;

    uint16_t priority = 0;

    uint32_t totalRequests = 0;

    uint32_t failedRequests = 0;

    String lastError = "";

};


// ============================================================
// 16. LIVE AI PROVIDER
// ============================================================

struct LiveProvider {

    String id = "";

    String name = "";

    String provider = "gemini";

    String model = "";

    String baseUrl = "";

    String apiKey = "";

    bool enabled = false;

    bool isDefault = false;

    bool supportsAudioInput = false;

    bool supportsAudioOutput = false;

    bool supportsRealtime = false;

    uint16_t priority = 0;

    uint16_t timeout = 30000;

    uint32_t totalRequests = 0;

    uint32_t failedRequests = 0;

    String lastError = "";

};


// ============================================================
// 17. HOME SERVER
// ============================================================

struct HomeServer {

    String id = "";

    String name = "";

    String type = "homeassistant";

    String baseUrl = "";

    String apiKey = "";

    String username = "";

    String password = "";

    bool enabled = false;

    bool isDefault = false;

    bool useSSL = false;

    uint16_t port = 8123;

    uint32_t lastConnection = 0;

    String lastError = "";

};


// ============================================================
// 18. DEVICE SETTINGS
// ============================================================

struct DeviceSettings {

    String deviceName = TOKML_DEVICE_NAME;

    String deviceId = TOKML_DEVICE_ID;

    String firmwareVersion = TOKML_FIRMWARE_VERSION;

    PersonalitySettings personality;

    AudioSettings audio;

    WifiSettings wifi;

    bool firstBoot = true;

    bool setupCompleted = false;

    bool debugMode = false;

    bool enableWebInterface = true;

    bool enableWebSocket = true;

    bool enableHomeControl = true;

    bool enableChat = true;

    bool enableLiveAI = true;

    // Active assistant mode: local, gemini_live, or another configured provider.
    String aiMode = "local";

    bool enableAuthentication = true;

    bool enableSensors = true;

    bool enableDisplay = true;

    bool enableSleepMode = true;

    bool enableWakeWord = true;

    uint32_t bootCount = 0;

    uint32_t uptime = 0;

};


// ============================================================
// 19. CHAT MESSAGE
// ============================================================

struct ChatMessage {

    String id = "";

    MessageRole role = ROLE_USER;

    String content = "";

    String timestamp = "";

    String providerId = "";

    String model = "";

    bool isVoiceMessage = false;

    bool isStreaming = false;

};


// ============================================================
// 20. CHAT RESULT
// ============================================================

struct ChatResult {

    bool success = false;

    String response = "";

    String error = "";

    String providerId = "";

    String model = "";

    uint32_t responseTime = 0;

    uint32_t inputTokens = 0;

    uint32_t outputTokens = 0;

};


// ============================================================
// 21. HOME ACTION RESULT
// ============================================================

struct HomeActionResult {

    bool success = false;

    String action = "";

    String entityId = "";

    String message = "";

    String error = "";

    String response = "";

};


// ============================================================
// 22. SENSOR DATA
// ============================================================

struct SensorData {

    bool radarConnected = false;

    bool presenceDetected = false;

    bool movingTarget = false;

    bool stationaryTarget = false;

    uint16_t movingDistance = 0;

    uint16_t stationaryDistance = 0;

    uint8_t movingEnergy = 0;

    uint8_t stationaryEnergy = 0;

    bool touchDetected = false;

    uint32_t lastUpdate = 0;

};


// ============================================================
// 23. SYSTEM STATUS
// ============================================================

struct SystemStatus {

    RobotState state = STATE_BOOTING;

    ConnectionState wifiState = CONNECTION_DISCONNECTED;

    AudioState audioState = AUDIO_STOPPED;

    bool wifiConnected = false;

    bool internetAvailable = false;

    bool microphoneReady = false;

    bool speakerReady = false;

    bool displayReady = false;

    bool radarReady = false;

    bool filesystemReady = false;

    uint32_t freeHeap = 0;

    uint32_t uptime = 0;

    int32_t wifiRSSI = 0;

};


// ============================================================
// 24. AUTHENTICATION SESSION
// ============================================================

struct WakeWordConfig {

    String phrase = "";

    bool enabled = true;

    float sensitivity = 0.7f;

};


struct AuthSession {

    String token = "";

    uint32_t createdAt = 0;

};


// ============================================================
// END OF PART 1
// ============================================================


// ============================================================
// TOKML AI SMART - FIRMWARE v3.0.2
// PART 2 OF 6
// StorageManager + WifiManager + DisplayManager
// ============================================================


// ============================================================
// 26. STORAGE MANAGER
// ============================================================

class StorageManager {

private:

    Preferences _prefs;

    bool _ready = false;

    bool writeJsonFile(const char* path, JsonDocument& doc) {

        if (!_ready) return false;

        File file = SPIFFS.open(path, FILE_WRITE);

        if (!file) return false;

        size_t written = serializeJson(doc, file);

        file.close();

        return written > 0;
    }


    bool readJsonFile(const char* path, JsonDocument& doc) {

        if (!_ready) return false;

        if (!SPIFFS.exists(path)) return false;

        File file = SPIFFS.open(path, FILE_READ);

        if (!file) return false;

        DeserializationError error = deserializeJson(doc, file);

        file.close();

        return !error;
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        if (!SPIFFS.begin(true)) {

            _ready = false;

            return false;
        }

        if (!_prefs.begin(PREFERENCES_NAMESPACE, false)) {

            _ready = false;

            return false;
        }

        _ready = true;

        return true;
    }


    bool isReady() {

        return _ready;
    }


    // --------------------------------------------------------
    // BOOT COUNTER
    // --------------------------------------------------------

    uint32_t bumpBootCount() {

        if (!_ready) return 0;

        uint32_t count = _prefs.getUInt(PREF_BOOT_COUNT, 0);

        count++;

        _prefs.putUInt(PREF_BOOT_COUNT, count);

        return count;
    }


    uint32_t getBootCount() {

        if (!_ready) return 0;

        return _prefs.getUInt(PREF_BOOT_COUNT, 0);
    }


    // --------------------------------------------------------
    // DEVICE SETTINGS
    // --------------------------------------------------------

    bool saveSettings(const DeviceSettings& settings) {

        if (!_ready) return false;

        DynamicJsonDocument doc(16384);

        doc["deviceName"] = settings.deviceName;

        doc["deviceId"] = settings.deviceId;

        doc["firmwareVersion"] = settings.firmwareVersion;

        doc["firstBoot"] = settings.firstBoot;

        doc["setupCompleted"] = settings.setupCompleted;

        doc["debugMode"] = settings.debugMode;

        doc["enableWebInterface"] = settings.enableWebInterface;

        doc["enableWebSocket"] = settings.enableWebSocket;

        doc["enableHomeControl"] = settings.enableHomeControl;

        doc["enableChat"] = settings.enableChat;

        doc["enableLiveAI"] = settings.enableLiveAI;
        doc["aiMode"] = settings.aiMode;

        doc["enableAuthentication"] = settings.enableAuthentication;

        doc["enableSensors"] = settings.enableSensors;

        doc["enableDisplay"] = settings.enableDisplay;

        doc["enableSleepMode"] = settings.enableSleepMode;

        doc["enableWakeWord"] = settings.enableWakeWord;

        doc["bootCount"] = settings.bootCount;


        JsonObject personality = doc.createNestedObject("personality");

        personality["name"] = settings.personality.name;

        personality["description"] = settings.personality.description;

        personality["language"] = settings.personality.language;

        personality["systemPrompt"] = settings.personality.systemPrompt;

        personality["wakeWord"] = settings.personality.wakeWord;

        personality["usePersonality"] = settings.personality.usePersonality;

        personality["friendlyMode"] = settings.personality.friendlyMode;

        personality["allowHumor"] = settings.personality.allowHumor;

        personality["conciseResponses"] = settings.personality.conciseResponses;

        personality["temperature"] = settings.personality.temperature;

        personality["voiceGender"] = settings.personality.voiceGender;

        personality["voicePreset"] = settings.personality.voicePreset;

        personality["eyeColor"] = settings.personality.eyeColor;

        personality["lightColor"] = settings.personality.lightColor;

        personality["mouthShape"] = settings.personality.mouthShape;


        JsonObject audio = doc.createNestedObject("audio");

        audio["microphoneEnabled"] = settings.audio.microphoneEnabled;

        audio["speakerEnabled"] = settings.audio.speakerEnabled;

        audio["voiceActivationEnabled"] = settings.audio.voiceActivationEnabled;

        audio["wakeWordEnabled"] = settings.audio.wakeWordEnabled;

        audio["voiceResponseEnabled"] = settings.audio.voiceResponseEnabled;

        audio["noiseReductionEnabled"] = settings.audio.noiseReductionEnabled;

        audio["vadEnabled"] = settings.audio.vadEnabled;

        audio["volume"] = settings.audio.volume;

        audio["microphoneGain"] = settings.audio.microphoneGain;

        audio["vadThreshold"] = settings.audio.vadThreshold;

        audio["microphoneSampleRate"] = settings.audio.microphoneSampleRate;

        audio["speakerSampleRate"] = settings.audio.speakerSampleRate;

        audio["silenceTimeout"] = settings.audio.silenceTimeout;

        audio["sleepTimeout"] = settings.audio.sleepTimeout;


        JsonObject wifi = doc.createNestedObject("wifi");

        wifi["ssid"] = settings.wifi.ssid;

        wifi["password"] = settings.wifi.password;

        wifi["enabled"] = settings.wifi.enabled;

        wifi["autoConnect"] = settings.wifi.autoConnect;

        wifi["useStaticIP"] = settings.wifi.useStaticIP;

        wifi["ipAddress"] = settings.wifi.ipAddress;

        wifi["gateway"] = settings.wifi.gateway;

        wifi["subnet"] = settings.wifi.subnet;

        wifi["dns1"] = settings.wifi.dns1;

        wifi["dns2"] = settings.wifi.dns2;

        wifi["apEnabled"] = settings.wifi.apEnabled;

        wifi["apSSID"] = settings.wifi.apSSID;

        wifi["apPassword"] = settings.wifi.apPassword;


        return writeJsonFile(SETTINGS_FILE, doc);
    }


    bool loadSettings(DeviceSettings& settings) {

        if (!_ready) return false;

        DynamicJsonDocument doc(16384);

        if (!readJsonFile(SETTINGS_FILE, doc)) {

            return false;
        }


        settings.deviceName = doc["deviceName"] | settings.deviceName;

        settings.deviceId = doc["deviceId"] | settings.deviceId;

        settings.firmwareVersion = doc["firmwareVersion"] | settings.firmwareVersion;

        settings.firstBoot = doc["firstBoot"] | settings.firstBoot;

        settings.setupCompleted = doc["setupCompleted"] | settings.setupCompleted;

        settings.debugMode = doc["debugMode"] | settings.debugMode;

        settings.enableWebInterface = doc["enableWebInterface"] | settings.enableWebInterface;

        settings.enableWebSocket = doc["enableWebSocket"] | settings.enableWebSocket;

        settings.enableHomeControl = doc["enableHomeControl"] | settings.enableHomeControl;

        settings.enableChat = doc["enableChat"] | settings.enableChat;

        settings.enableLiveAI = doc["enableLiveAI"] | settings.enableLiveAI;
        settings.aiMode = doc["aiMode"] | settings.aiMode;

        settings.enableAuthentication = doc["enableAuthentication"] | settings.enableAuthentication;

        settings.enableSensors = doc["enableSensors"] | settings.enableSensors;

        settings.enableDisplay = doc["enableDisplay"] | settings.enableDisplay;

        settings.enableSleepMode = doc["enableSleepMode"] | settings.enableSleepMode;

        settings.enableWakeWord = doc["enableWakeWord"] | settings.enableWakeWord;

        settings.bootCount = doc["bootCount"] | settings.bootCount;


        JsonObjectConst personality = doc["personality"];

        if (!personality.isNull()) {

            settings.personality.name = personality["name"] | settings.personality.name;

            settings.personality.description = personality["description"] | settings.personality.description;

            settings.personality.language = personality["language"] | settings.personality.language;

            settings.personality.systemPrompt = personality["systemPrompt"] | settings.personality.systemPrompt;

            settings.personality.wakeWord = personality["wakeWord"] | settings.personality.wakeWord;

            settings.personality.usePersonality = personality["usePersonality"] | settings.personality.usePersonality;

            settings.personality.friendlyMode = personality["friendlyMode"] | settings.personality.friendlyMode;

            settings.personality.allowHumor = personality["allowHumor"] | settings.personality.allowHumor;

            settings.personality.conciseResponses = personality["conciseResponses"] | settings.personality.conciseResponses;

            settings.personality.temperature = personality["temperature"] | settings.personality.temperature;

            settings.personality.voiceGender = personality["voiceGender"] | settings.personality.voiceGender;

            settings.personality.voicePreset = personality["voicePreset"] | settings.personality.voicePreset;

            settings.personality.eyeColor = personality["eyeColor"] | settings.personality.eyeColor;

            settings.personality.lightColor = personality["lightColor"] | settings.personality.lightColor;

            settings.personality.mouthShape = personality["mouthShape"] | settings.personality.mouthShape;
        }


        JsonObjectConst audio = doc["audio"];

        if (!audio.isNull()) {

            settings.audio.microphoneEnabled = audio["microphoneEnabled"] | settings.audio.microphoneEnabled;

            settings.audio.speakerEnabled = audio["speakerEnabled"] | settings.audio.speakerEnabled;

            settings.audio.voiceActivationEnabled = audio["voiceActivationEnabled"] | settings.audio.voiceActivationEnabled;

            settings.audio.wakeWordEnabled = audio["wakeWordEnabled"] | settings.audio.wakeWordEnabled;

            settings.audio.voiceResponseEnabled = audio["voiceResponseEnabled"] | settings.audio.voiceResponseEnabled;

            settings.audio.noiseReductionEnabled = audio["noiseReductionEnabled"] | settings.audio.noiseReductionEnabled;

            settings.audio.vadEnabled = audio["vadEnabled"] | settings.audio.vadEnabled;

            settings.audio.volume = audio["volume"] | settings.audio.volume;

            settings.audio.microphoneGain = audio["microphoneGain"] | settings.audio.microphoneGain;

            settings.audio.vadThreshold = audio["vadThreshold"] | settings.audio.vadThreshold;

            settings.audio.microphoneSampleRate = audio["microphoneSampleRate"] | settings.audio.microphoneSampleRate;

            settings.audio.speakerSampleRate = audio["speakerSampleRate"] | settings.audio.speakerSampleRate;

            settings.audio.silenceTimeout = audio["silenceTimeout"] | settings.audio.silenceTimeout;

            settings.audio.sleepTimeout = audio["sleepTimeout"] | settings.audio.sleepTimeout;
        }


        JsonObjectConst wifi = doc["wifi"];

        if (!wifi.isNull()) {

            settings.wifi.ssid = wifi["ssid"] | settings.wifi.ssid;

            settings.wifi.password = wifi["password"] | settings.wifi.password;

            settings.wifi.enabled = wifi["enabled"] | settings.wifi.enabled;

            settings.wifi.autoConnect = wifi["autoConnect"] | settings.wifi.autoConnect;

            settings.wifi.useStaticIP = wifi["useStaticIP"] | settings.wifi.useStaticIP;

            settings.wifi.ipAddress = wifi["ipAddress"] | settings.wifi.ipAddress;

            settings.wifi.gateway = wifi["gateway"] | settings.wifi.gateway;

            settings.wifi.subnet = wifi["subnet"] | settings.wifi.subnet;

            settings.wifi.dns1 = wifi["dns1"] | settings.wifi.dns1;

            settings.wifi.dns2 = wifi["dns2"] | settings.wifi.dns2;

            settings.wifi.apEnabled = wifi["apEnabled"] | settings.wifi.apEnabled;

            settings.wifi.apSSID = wifi["apSSID"] | settings.wifi.apSSID;

            settings.wifi.apPassword = wifi["apPassword"] | settings.wifi.apPassword;
        }


        return true;
    }


    // --------------------------------------------------------
    // CHAT PROVIDERS
    // --------------------------------------------------------

    bool saveChatProviders(const std::vector<ChatProvider>& providers) {

        if (!_ready) return false;

        DynamicJsonDocument doc(12288);

        JsonArray array = doc.to<JsonArray>();

        for (const auto& p : providers) {

            JsonObject item = array.createNestedObject();

            item["id"] = p.id;

            item["name"] = p.name;

            item["provider"] = p.provider;

            item["model"] = p.model;

            item["baseUrl"] = p.baseUrl;

            item["apiKey"] = p.apiKey;

            item["organization"] = p.organization;

            item["enabled"] = p.enabled;

            item["isDefault"] = p.isDefault;

            item["supportsStreaming"] = p.supportsStreaming;

            item["supportsTools"] = p.supportsTools;

            item["timeout"] = p.timeout;

            item["priority"] = p.priority;
        }

        return writeJsonFile(CHAT_PROVIDERS_FILE, doc);
    }


    bool loadChatProviders(std::vector<ChatProvider>& providers) {

        if (!_ready) return false;

        DynamicJsonDocument doc(12288);

        if (!readJsonFile(CHAT_PROVIDERS_FILE, doc)) return false;

        if (!doc.is<JsonArray>()) return false;

        providers.clear();

        for (JsonObject item : doc.as<JsonArray>()) {

            if (providers.size() >= MAX_CHAT_PROVIDERS) break;

            ChatProvider p;

            p.id = item["id"] | "";

            p.name = item["name"] | "";

            p.provider = item["provider"] | "custom";

            p.model = item["model"] | "";

            p.baseUrl = item["baseUrl"] | "";

            p.apiKey = item["apiKey"] | "";

            p.organization = item["organization"] | "";

            p.enabled = item["enabled"] | false;

            p.isDefault = item["isDefault"] | false;

            p.supportsStreaming = item["supportsStreaming"] | false;

            p.supportsTools = item["supportsTools"] | false;

            p.timeout = item["timeout"] | 30000;

            p.priority = item["priority"] | 0;

            providers.push_back(p);
        }

        return true;
    }


    // --------------------------------------------------------
    // LIVE PROVIDERS
    // --------------------------------------------------------

    bool saveLiveProviders(const std::vector<LiveProvider>& providers) {

        if (!_ready) return false;

        DynamicJsonDocument doc(12288);

        JsonArray array = doc.to<JsonArray>();

        for (const auto& p : providers) {

            JsonObject item = array.createNestedObject();

            item["id"] = p.id;

            item["name"] = p.name;

            item["provider"] = p.provider;

            item["model"] = p.model;

            item["baseUrl"] = p.baseUrl;

            item["apiKey"] = p.apiKey;

            item["enabled"] = p.enabled;

            item["isDefault"] = p.isDefault;

            item["supportsAudioInput"] = p.supportsAudioInput;

            item["supportsAudioOutput"] = p.supportsAudioOutput;

            item["supportsRealtime"] = p.supportsRealtime;

            item["priority"] = p.priority;

            item["timeout"] = p.timeout;
        }

        return writeJsonFile(LIVE_PROVIDERS_FILE, doc);
    }


    bool loadLiveProviders(std::vector<LiveProvider>& providers) {

        if (!_ready) return false;

        DynamicJsonDocument doc(12288);

        if (!readJsonFile(LIVE_PROVIDERS_FILE, doc)) return false;

        if (!doc.is<JsonArray>()) return false;

        providers.clear();

        for (JsonObject item : doc.as<JsonArray>()) {

            if (providers.size() >= MAX_LIVE_PROVIDERS) break;

            LiveProvider p;

            p.id = item["id"] | "";

            p.name = item["name"] | "";

            p.provider = item["provider"] | "gemini";

            p.model = item["model"] | "";

            p.baseUrl = item["baseUrl"] | "";

            p.apiKey = item["apiKey"] | "";

            p.enabled = item["enabled"] | false;

            p.isDefault = item["isDefault"] | false;

            p.supportsAudioInput = item["supportsAudioInput"] | false;

            p.supportsAudioOutput = item["supportsAudioOutput"] | false;

            p.supportsRealtime = item["supportsRealtime"] | false;

            p.priority = item["priority"] | 0;

            p.timeout = item["timeout"] | 30000;

            providers.push_back(p);
        }

        return true;
    }


    // --------------------------------------------------------
    // HOME SERVERS
    // --------------------------------------------------------

    bool saveServers(const std::vector<HomeServer>& servers) {

        if (!_ready) return false;

        DynamicJsonDocument doc(12288);

        JsonArray array = doc.to<JsonArray>();

        for (const auto& s : servers) {

            JsonObject item = array.createNestedObject();

            item["id"] = s.id;

            item["name"] = s.name;

            item["type"] = s.type;

            item["baseUrl"] = s.baseUrl;

            item["apiKey"] = s.apiKey;

            item["username"] = s.username;

            item["password"] = s.password;

            item["enabled"] = s.enabled;

            item["isDefault"] = s.isDefault;

            item["useSSL"] = s.useSSL;

            item["port"] = s.port;
        }

        return writeJsonFile(SERVERS_FILE, doc);
    }


    bool loadServers(std::vector<HomeServer>& servers) {

        if (!_ready) return false;

        DynamicJsonDocument doc(12288);

        if (!readJsonFile(SERVERS_FILE, doc)) return false;

        if (!doc.is<JsonArray>()) return false;

        servers.clear();

        for (JsonObject item : doc.as<JsonArray>()) {

            if (servers.size() >= MAX_SERVERS) break;

            HomeServer s;

            s.id = item["id"] | "";

            s.name = item["name"] | "";

            s.type = item["type"] | "homeassistant";

            s.baseUrl = item["baseUrl"] | "";

            s.apiKey = item["apiKey"] | "";

            s.username = item["username"] | "";

            s.password = item["password"] | "";

            s.enabled = item["enabled"] | false;

            s.isDefault = item["isDefault"] | false;

            s.useSSL = item["useSSL"] | false;

            s.port = item["port"] | 8123;

            servers.push_back(s);
        }

        return true;
    }


    // --------------------------------------------------------
    // WAKE WORDS
    // --------------------------------------------------------

    bool saveWakeWords(const std::vector<WakeWordConfig>& words) {

        if (!_ready) return false;

        DynamicJsonDocument doc(4096);

        JsonArray array = doc.to<JsonArray>();

        for (const auto& w : words) {

            JsonObject item = array.createNestedObject();

            item["phrase"] = w.phrase;

            item["enabled"] = w.enabled;

            item["sensitivity"] = w.sensitivity;
        }

        return writeJsonFile(WAKE_WORDS_FILE, doc);
    }


    bool loadWakeWords(std::vector<WakeWordConfig>& words) {

        if (!_ready) return false;

        DynamicJsonDocument doc(4096);

        if (!readJsonFile(WAKE_WORDS_FILE, doc)) return false;

        if (!doc.is<JsonArray>()) return false;

        words.clear();

        for (JsonObject item : doc.as<JsonArray>()) {

            if (words.size() >= MAX_WAKE_WORDS) break;

            WakeWordConfig w;

            w.phrase = item["phrase"] | "";

            w.enabled = item["enabled"] | true;

            w.sensitivity = item["sensitivity"] | 0.7f;

            words.push_back(w);
        }

        return true;
    }


    // --------------------------------------------------------
    // FILE OPERATIONS
    // --------------------------------------------------------

    bool fileExists(const char* path) {

        return _ready && SPIFFS.exists(path);
    }


    bool deleteFile(const char* path) {

        if (!_ready) return false;

        if (!SPIFFS.exists(path)) return true;

        return SPIFFS.remove(path);
    }


    size_t getTotalBytes() {

        if (!_ready) return 0;

        return SPIFFS.totalBytes();
    }


    size_t getUsedBytes() {

        if (!_ready) return 0;

        return SPIFFS.usedBytes();
    }


    void end() {

        if (_ready) {

            _prefs.end();

            _ready = false;
        }
    }

};


// ============================================================
// 27. WIFI MANAGER
// ============================================================

class WifiManager {

private:

    WifiSettings _settings;

    ConnectionState _state = CONNECTION_DISCONNECTED;

    uint32_t _lastReconnectAttempt = 0;

    uint32_t _connectStartedAt = 0;

    bool _attemptTimedOut = false;

    bool _apStarted = false;

    bool _stationStarted = false;


    bool parseIP(const String& value, IPAddress& result) {

        return result.fromString(value);
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin(const WifiSettings& settings) {

        _settings = settings;

        WiFi.persistent(false);

        WiFi.setSleep(false);

        WiFi.setAutoReconnect(true);


        if (_settings.apEnabled) {

            if (!startAccessPoint()) {

                Serial.println("[WiFi] Access Point failed");

            } else {

                Serial.println("[WiFi] Access Point started");
            }
        }


        if (_settings.enabled && _settings.ssid.length() > 0) {

            Serial.printf("[WiFi] Saved station credentials found for '%s'; starting connection.\n", _settings.ssid.c_str());
            connect();
        } else {
            Serial.println("[WiFi] No enabled saved station credentials; AP remains available.");
        }

        return true;
    }


    // --------------------------------------------------------
    // ACCESS POINT
    // --------------------------------------------------------

    bool startAccessPoint() {

        String apName = _settings.apSSID;

        String apPassword = _settings.apPassword;


        if (apName.length() == 0) {

            apName = WIFI_AP_SSID;
        }


        if (apPassword.length() < 8) {

            apPassword = WIFI_AP_PASSWORD;
        }


        WiFi.mode(WIFI_AP_STA);


        if (!WiFi.softAPConfig(
            WIFI_AP_IP,
            WIFI_AP_GATEWAY,
            WIFI_AP_SUBNET
        )) {

            return false;
        }


        _apStarted = WiFi.softAP(
            apName.c_str(),
            apPassword.c_str()
        );


        if (_apStarted) {

            Serial.print("[WiFi] AP IP: ");

            Serial.println(WiFi.softAPIP());
        }

        return _apStarted;
    }


    void stopAccessPoint() {

        if (_apStarted) {

            WiFi.softAPdisconnect(true);

            _apStarted = false;
        }
    }


    bool isAccessPointActive() {

        return _apStarted;
    }


    // --------------------------------------------------------
    // STATION CONNECTION
    // --------------------------------------------------------

    bool connect() {

        if (!_settings.enabled || _settings.ssid.length() == 0) {

            _state = CONNECTION_DISCONNECTED;

            return false;
        }


        _state = CONNECTION_CONNECTING;


        // Keep the provisioning AP alive while attempting or retrying STA.
        if (_settings.apEnabled || _apStarted) {
            WiFi.mode(WIFI_AP_STA);
        } else {
            WiFi.mode(WIFI_STA);
        }


        if (_settings.useStaticIP) {

            IPAddress ip;
            IPAddress gateway;
            IPAddress subnet;

            if (
                parseIP(_settings.ipAddress, ip) &&
                parseIP(_settings.gateway, gateway) &&
                parseIP(_settings.subnet, subnet)
            ) {

                IPAddress dns1;
                IPAddress dns2;

                bool hasDns1 = parseIP(_settings.dns1, dns1);

                bool hasDns2 = parseIP(_settings.dns2, dns2);

                if (hasDns1 && hasDns2) {

                    WiFi.config(ip, gateway, subnet, dns1, dns2);

                } else if (hasDns1) {

                    WiFi.config(ip, gateway, subnet, dns1);

                } else {

                    WiFi.config(ip, gateway, subnet);
                }
            }
        } else {

            WiFi.config(
                INADDR_NONE,
                INADDR_NONE,
                INADDR_NONE
            );
        }


        WiFi.begin(
            _settings.ssid.c_str(),
            _settings.password.c_str()
        );


        _stationStarted = true;
        _attemptTimedOut = false;
        _connectStartedAt = millis();
        _lastReconnectAttempt = _connectStartedAt;

        Serial.printf("[WiFi] Connecting to '%s' (nonblocking timeout %lu ms); AP IP remains %s.\n",
            _settings.ssid.c_str(), (unsigned long)WIFI_CONNECT_TIMEOUT,
            _apStarted ? WiFi.softAPIP().toString().c_str() : "disabled");

        return true;
    }


    // --------------------------------------------------------
    // UPDATE SETTINGS
    // --------------------------------------------------------

    void updateSettings(const WifiSettings& settings) {

        bool changed =
            settings.ssid != _settings.ssid ||
            settings.password != _settings.password ||
            settings.enabled != _settings.enabled ||
            settings.useStaticIP != _settings.useStaticIP ||
            settings.ipAddress != _settings.ipAddress ||
            settings.gateway != _settings.gateway ||
            settings.subnet != _settings.subnet ||
            settings.dns1 != _settings.dns1 ||
            settings.dns2 != _settings.dns2;


        _settings = settings;


        if (_settings.apEnabled && !_apStarted) {

            startAccessPoint();
        }


        if (!_settings.apEnabled && _apStarted) {

            stopAccessPoint();
        }


        if (!_settings.enabled) {

            WiFi.disconnect(false);

            _stationStarted = false;

            _state = CONNECTION_DISCONNECTED;

            return;
        }


        if (changed || !_stationStarted) {

            connect();
        }
    }


    // --------------------------------------------------------
    // CONNECTION MONITOR
    // --------------------------------------------------------

    static const char* statusName(wl_status_t status) {
        switch (status) {
            case WL_IDLE_STATUS: return "idle";
            case WL_NO_SSID_AVAIL: return "SSID not found";
            case WL_SCAN_COMPLETED: return "scan completed";
            case WL_CONNECTED: return "connected";
            case WL_CONNECT_FAILED: return "authentication/connection failed";
            case WL_CONNECTION_LOST: return "connection lost";
            case WL_DISCONNECTED: return "disconnected";
            default: return "unknown WiFi.status()";
        }
    }

    void loop() {
        wl_status_t status = WiFi.status();
        uint32_t now = millis();

        if (status == WL_CONNECTED) {
            if (_state != CONNECTION_CONNECTED) {
                Serial.printf("[WiFi] Connected to '%s'; station IP=%s gateway=%s; AP IP=%s.\n",
                    _settings.ssid.c_str(), WiFi.localIP().toString().c_str(),
                    WiFi.gatewayIP().toString().c_str(),
                    _apStarted ? WiFi.softAPIP().toString().c_str() : "disabled");
            }
            _state = CONNECTION_CONNECTED;
            _stationStarted = true;
            _attemptTimedOut = false;
            return;
        }

        if (_stationStarted && _state == CONNECTION_CONNECTED) {
            Serial.printf("[WiFi] Station link lost (reason: %s, status=%d); AP remains %s.\n",
                statusName(status), (int)status,
                _apStarted ? WiFi.softAPIP().toString().c_str() : "disabled");
            _state = CONNECTION_DISCONNECTED;
            _connectStartedAt = now;
            _attemptTimedOut = true;
            _lastReconnectAttempt = now;
        } else if (_state == CONNECTION_CONNECTING && !_attemptTimedOut &&
                   now - _connectStartedAt >= WIFI_CONNECT_TIMEOUT) {
            Serial.printf("[WiFi] Connection timed out after %lu ms (reason: %s, status=%d). AP remains %s; retry in %lu ms.\n",
                (unsigned long)WIFI_CONNECT_TIMEOUT, statusName(status), (int)status,
                _apStarted ? WiFi.softAPIP().toString().c_str() : "disabled",
                (unsigned long)WIFI_RECONNECT_INTERVAL);
            WiFi.disconnect(false, false);
            _state = CONNECTION_ERROR;
            _stationStarted = false;
            _attemptTimedOut = true;
            _lastReconnectAttempt = now;
        }

        if (!_settings.enabled || _settings.ssid.length() == 0) return;
        if (now - _lastReconnectAttempt >= WIFI_RECONNECT_INTERVAL) {
            Serial.printf("[WiFi] Automatic retry (reason: %s, status=%d).\n", statusName(status), (int)status);
            connect();
        }
    }

    bool retryNow() {
        if (!_settings.enabled || _settings.ssid.isEmpty()) {
            Serial.println("[WiFi] Manual retry rejected: credentials are disabled or SSID is empty.");
            return false;
        }
        Serial.printf("[WiFi] Manual connection retry requested for '%s'.\n", _settings.ssid.c_str());
        return connect();
    }


    // --------------------------------------------------------
    // STATUS
    // --------------------------------------------------------

    bool isConnected() {

        return WiFi.status() == WL_CONNECTED;
    }


    ConnectionState getState() {

        if (isConnected()) {

            return CONNECTION_CONNECTED;
        }

        return _state;
    }


    String getLocalIP() {
        if (isConnected()) return WiFi.localIP().toString();
        if (_apStarted) return WiFi.softAPIP().toString();
        return "0.0.0.0";
    }

    String getAccessPointIP() {
        return _apStarted ? WiFi.softAPIP().toString() : String("0.0.0.0");
    }

    String getRouterIP() {
        return isConnected() ? WiFi.gatewayIP().toString() : String("0.0.0.0");
    }


    String getSSID() {

        return _settings.ssid;
    }


    int32_t getRSSI() {

        if (!isConnected()) return 0;

        return WiFi.RSSI();
    }


    bool isInternetConnected() {

        return isConnected();
    }


    uint8_t getConnectedClients() {

        if (!_apStarted) return 0;

        return WiFi.softAPgetStationNum();
    }


    void disconnect() {

        WiFi.disconnect(false);

        _state = CONNECTION_DISCONNECTED;

        _stationStarted = false;
    }

};


// ============================================================
// 28. DISPLAY MANAGER
// ============================================================

class DisplayManager {

private:

    // Pass SCL/SDA explicitly so U8g2 does not fall back to the default
    // ESP32 I2C pins (21/22) and silently override Wire.begin(22, 23).
    U8G2_SH1106_128X64_NONAME_F_HW_I2C _display =
        U8G2_SH1106_128X64_NONAME_F_HW_I2C(
            U8G2_R0,
            U8X8_PIN_NONE,
            OLED_SCL_PIN,
            OLED_SDA_PIN
        );


    RobotState _state = STATE_BOOTING;

    bool _ready = false;

    uint32_t _lastUpdate = 0;

    String _message = "Starting TOKML";

    String _aiMode = "local";


    const char* getStateText(RobotState state) {

        switch (state) {

            case STATE_BOOTING:
                return "BOOTING";

            case STATE_SETUP:
                return "SETUP";

            case STATE_IDLE:
                return "IDLE";

            case STATE_LISTENING:
                return "LISTENING";

            case STATE_WAKE_DETECTED:
                return "WAKE DETECTED";

            case STATE_PROCESSING:
                return "PROCESSING";

            case STATE_THINKING:
                return "THINKING";

            case STATE_SPEAKING:
                return "SPEAKING";

            case STATE_SLEEPING:
                return "SLEEPING";

            case STATE_ERROR:
                return "ERROR";

            case STATE_OFFLINE:
                return "OFFLINE";

            case STATE_HAPPY:
                return "HAPPY";

            default:
                return "UNKNOWN";
        }
    }


    void drawRobotFace() {
        // Lightweight 128x64 translation of the web reference face.
        // The current hardware is SH1106 monochrome; the geometry is kept
        // identical so a future ST7735 renderer can reuse the same layout.
        _display.drawRFrame(7, 14, 114, 39, 10);
        _display.drawRFrame(9, 16, 110, 35, 8);
        const bool closed = (_state == STATE_SLEEPING);
        const bool error = (_state == STATE_ERROR || _state == STATE_OFFLINE);
        const int look = (millis() / 900) % 3 - 1;
        if (closed) {
            _display.drawLine(30, 31, 47, 31);
            _display.drawLine(81, 31, 98, 31);
        } else if (error) {
            _display.drawLine(30, 24, 46, 38); _display.drawLine(46, 24, 30, 38);
            _display.drawLine(82, 24, 98, 38); _display.drawLine(98, 24, 82, 38);
        } else {
            _display.drawCircle(38, 31, 10);
            _display.drawCircle(90, 31, 10);
            _display.drawDisc(38 + look * 2, 31, 5);
            _display.drawDisc(90 + look * 2, 31, 5);
            _display.drawPixel(36 + look * 2, 29);
            _display.drawPixel(88 + look * 2, 29);
        }
        if (_state == STATE_SPEAKING) {
            int open = 4 + ((millis() / 130) % 3) * 2;
            _display.drawRFrame(55, 41, 18, open + 5, 3);
        } else if (_state == STATE_HAPPY) {
            _display.drawArc(64, 39, 11, 20, 160);
        } else if (closed) {
            _display.drawLine(57, 43, 71, 43);
        } else {
            _display.drawLine(57, 43, 71, 43);
        }
    }

    void render() {

        if (!_ready) return;

        _display.clearBuffer();


        _display.setFont(u8g2_font_5x8_tf);
        _display.drawStr(0, 8, "TOKML AI");
        _display.drawStr(86, 8, "WiFi");
        _display.drawHLine(0, 11, 128);


        drawRobotFace();


        _display.drawHLine(0, 55, 128);


        _display.setFont(u8g2_font_5x8_tf);

        String footer = (_aiMode == "gemini_live") ? "LIVE " : "LOCAL ";
        footer += getStateText(_state);
        _display.drawStr(0, 63, footer.c_str());


        _display.sendBuffer();
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        Wire.begin(
            OLED_SDA_PIN,
            OLED_SCL_PIN
        );


        _display.setI2CAddress(
            OLED_ADDRESS << 1
        );


        _ready = _display.begin();


        if (!_ready) {

            Serial.println("[Display] Initialization failed");

            return false;
        }


        _display.setContrast(180);

        _display.clearBuffer();

        _display.setFont(u8g2_font_6x10_tf);

        _display.drawStr(15, 25, "TOKML AI SMART");

        _display.drawStr(28, 43, "Starting...");

        _display.sendBuffer();


        Serial.println("[Display] SH1106 ready");

        return true;
    }


    // --------------------------------------------------------
    // STATE CONTROL
    // --------------------------------------------------------

    void setAIMode(const String& mode) {
        _aiMode = mode;
    }

    void setState(RobotState state) {

        _state = state;
    }


    RobotState getState() {

        return _state;
    }


    // --------------------------------------------------------
    // MESSAGE DISPLAY
    // --------------------------------------------------------

    void showMessage(const String& message) {

        _message = message;

        if (!_ready) return;

        _display.clearBuffer();

        _display.setFont(u8g2_font_6x10_tf);

        _display.drawStr(
            0,
            12,
            "TOKML AI SMART"
        );

        _display.drawHLine(0, 16, 128);


        String line1 = message.substring(0, 20);

        String line2 = "";

        if (message.length() > 20) {

            line2 = message.substring(20, 40);
        }


        _display.drawStr(
            0,
            32,
            line1.c_str()
        );


        if (line2.length() > 0) {

            _display.drawStr(
                0,
                45,
                line2.c_str()
            );
        }


        _display.sendBuffer();
    }


    // --------------------------------------------------------
    // STATUS DISPLAY
    // --------------------------------------------------------

    void showStatus(
        const SystemStatus& status,
        const SensorData& sensors
    ) {

        if (!_ready) return;


        _state = status.state;


        uint32_t now = millis();

        if (
            now - _lastUpdate <
            DISPLAY_UPDATE_INTERVAL
        ) {

            return;
        }


        _lastUpdate = now;


        _display.clearBuffer();


        _display.setFont(u8g2_font_5x8_tf);
        _display.drawStr(0, 8, "TOKML AI");
        _display.drawStr(86, 8, status.wifiConnected ? "WiFi" : "OFF");
        _display.drawHLine(0, 11, 128);


        drawRobotFace();


        _display.drawHLine(0, 55, 128);


        _display.setFont(u8g2_font_5x8_tf);


        String statusLine = (_aiMode == "gemini_live") ? "LIVE " : "LOCAL ";
        statusLine += getStateText(status.state);
        statusLine += status.wifiConnected ? " W" : " X";


        _display.drawStr(
            0,
            63,
            statusLine.c_str()
        );


        _display.sendBuffer();
    }


    // --------------------------------------------------------
    // DISPLAY UPDATE
    // --------------------------------------------------------

    void loop() {

        uint32_t now = millis();

        if (
            now - _lastUpdate >=
            DISPLAY_UPDATE_INTERVAL
        ) {

            _lastUpdate = now;

            render();
        }
    }


    // --------------------------------------------------------
    // CONTROL
    // --------------------------------------------------------

    bool isReady() {

        return _ready;
    }


    void clear() {

        if (!_ready) return;

        _display.clearBuffer();

        _display.sendBuffer();
    }

};


// ============================================================
// END OF PART 2
// ============================================================


// ============================================================
// TOKML AI SMART - FIRMWARE v3.0.2
// PART 3 OF 6
// AudioManager + SensorManager + LiveAiManager
// ============================================================


// ============================================================
// 29. AUDIO MANAGER
// ============================================================

class AudioManager {

private:

    bool _microphoneReady = false;

    bool _speakerReady = false;

    bool _recording = false;

    bool _playing = false;

    AudioState _state = AUDIO_STOPPED;

    uint8_t _volume = AUDIO_DEFAULT_VOLUME;

    uint32_t _lastAudioActivity = 0;

    int16_t _audioBuffer[AUDIO_BUFFER_SIZE];


    // --------------------------------------------------------
    // MICROPHONE I2S CONFIGURATION
    // --------------------------------------------------------

    bool configureMicrophone() {

        i2s_config_t config = {};

        config.mode = (i2s_mode_t)(
            I2S_MODE_MASTER |
            I2S_MODE_RX
        );

        config.sample_rate = MIC_SAMPLE_RATE;

        config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;

        config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;

        config.communication_format = I2S_COMM_FORMAT_STAND_I2S;

        config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;

        config.dma_buf_count = 4;

        config.dma_buf_len = 256;

        config.use_apll = false;

        config.tx_desc_auto_clear = false;

        config.fixed_mclk = 0;


        i2s_pin_config_t pins = {};

        pins.bck_io_num = MIC1_BCLK_PIN;

        pins.ws_io_num = MIC1_WS_PIN;

        pins.data_out_num = I2S_PIN_NO_CHANGE;

        pins.data_in_num = MIC1_DATA_PIN;


        esp_err_t result = i2s_driver_install(
            MIC1_I2S_PORT,
            &config,
            0,
            nullptr
        );


        if (result != ESP_OK) {

            Serial.printf(
                "[Audio] Microphone driver error: %d\n",
                result
            );

            return false;
        }


        result = i2s_set_pin(
            MIC1_I2S_PORT,
            &pins
        );


        if (result != ESP_OK) {

            i2s_driver_uninstall(MIC1_I2S_PORT);

            return false;
        }


        i2s_zero_dma_buffer(MIC1_I2S_PORT);

        return true;
    }


    // --------------------------------------------------------
    // SPEAKER I2S CONFIGURATION
    // --------------------------------------------------------

    bool configureSpeaker() {

        i2s_config_t config = {};

        config.mode = (i2s_mode_t)(
            I2S_MODE_MASTER |
            I2S_MODE_TX
        );

        config.sample_rate = SPEAKER_SAMPLE_RATE;

        config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;

        config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;

        config.communication_format = I2S_COMM_FORMAT_STAND_I2S;

        config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;

        config.dma_buf_count = 4;

        config.dma_buf_len = 256;

        config.use_apll = false;

        config.tx_desc_auto_clear = true;

        config.fixed_mclk = 0;


        i2s_pin_config_t pins = {};

        pins.bck_io_num = SPEAKER_BCLK_PIN;

        pins.ws_io_num = SPEAKER_LRC_PIN;

        pins.data_out_num = SPEAKER_DIN_PIN;

        pins.data_in_num = I2S_PIN_NO_CHANGE;


        esp_err_t result = i2s_driver_install(
            SPEAKER_I2S_PORT,
            &config,
            0,
            nullptr
        );


        if (result != ESP_OK) {

            Serial.printf(
                "[Audio] Speaker driver error: %d\n",
                result
            );

            return false;
        }


        result = i2s_set_pin(
            SPEAKER_I2S_PORT,
            &pins
        );


        if (result != ESP_OK) {

            i2s_driver_uninstall(SPEAKER_I2S_PORT);

            return false;
        }


        i2s_zero_dma_buffer(SPEAKER_I2S_PORT);

        return true;
    }


    // --------------------------------------------------------
    // VOLUME PROCESSING
    // --------------------------------------------------------

    int16_t applyVolume(int16_t sample) {

        int32_t value = sample;

        value = value * _volume / 100;

        if (value > 32767) value = 32767;

        if (value < -32768) value = -32768;

        return (int16_t)value;
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        Serial.println("[Audio] Initializing...");


        pinMode(SPEAKER_SD_PIN, OUTPUT);

        digitalWrite(SPEAKER_SD_PIN, LOW);


        _microphoneReady = configureMicrophone();

        _speakerReady = configureSpeaker();


        if (_speakerReady) {

            digitalWrite(SPEAKER_SD_PIN, HIGH);
        }


        _state = AUDIO_STOPPED;


        Serial.printf(
            "[Audio] Microphone: %s\n",
            _microphoneReady ? "READY" : "FAILED"
        );


        Serial.printf(
            "[Audio] Speaker: %s\n",
            _speakerReady ? "READY" : "FAILED"
        );


        return _microphoneReady || _speakerReady;
    }


    // --------------------------------------------------------
    // MICROPHONE
    // --------------------------------------------------------

    bool startRecording() {

        if (!_microphoneReady) return false;

        if (_recording) return true;


        _recording = true;

        _playing = false;

        _state = AUDIO_RECORDING;

        _lastAudioActivity = millis();


        return true;
    }


    void stopRecording() {

        _recording = false;

        if (!_playing) {

            _state = AUDIO_STOPPED;
        }
    }


    size_t readSamples(
        int16_t* buffer,
        size_t sampleCount
    ) {

        if (!_microphoneReady || !_recording) {

            return 0;
        }

        if (buffer == nullptr || sampleCount == 0) {

            return 0;
        }


        size_t bytesRead = 0;

        size_t bytesToRead = sampleCount * sizeof(int16_t);


        esp_err_t result = i2s_read(
            MIC1_I2S_PORT,
            buffer,
            bytesToRead,
            &bytesRead,
            pdMS_TO_TICKS(AUDIO_READ_TIMEOUT)
        );


        if (result != ESP_OK) {

            return 0;
        }


        _lastAudioActivity = millis();

        return bytesRead / sizeof(int16_t);
    }


    // --------------------------------------------------------
    // SPEAKER
    // --------------------------------------------------------

    bool startPlayback() {

        if (!_speakerReady) return false;

        if (_playing) return true;


        _recording = false;

        _playing = true;

        _state = AUDIO_PLAYING;

        _lastAudioActivity = millis();


        return true;
    }


    size_t writeSamples(
        const int16_t* buffer,
        size_t sampleCount
    ) {

        if (!_speakerReady || !_playing) {

            return 0;
        }

        if (buffer == nullptr || sampleCount == 0) {

            return 0;
        }


        size_t count = sampleCount;

        if (count > AUDIO_BUFFER_SIZE) {

            count = AUDIO_BUFFER_SIZE;
        }


        for (size_t i = 0; i < count; i++) {

            _audioBuffer[i] = applyVolume(buffer[i]);
        }


        size_t bytesWritten = 0;


        esp_err_t result = i2s_write(
            SPEAKER_I2S_PORT,
            _audioBuffer,
            count * sizeof(int16_t),
            &bytesWritten,
            portMAX_DELAY
        );


        if (result != ESP_OK) {

            return 0;
        }


        _lastAudioActivity = millis();

        return bytesWritten / sizeof(int16_t);
    }


    void stopPlayback() {

        if (_speakerReady) {

            i2s_zero_dma_buffer(SPEAKER_I2S_PORT);
        }


        _playing = false;

        if (!_recording) {

            _state = AUDIO_STOPPED;
        }
    }


    void stop() {

        stopRecording();

        stopPlayback();

        _state = AUDIO_STOPPED;
    }


    // --------------------------------------------------------
    // VOLUME
    // --------------------------------------------------------

    void setVolume(uint8_t volume) {

        _volume = constrain(
            volume,
            AUDIO_MIN_VOLUME,
            AUDIO_MAX_VOLUME
        );
    }


    uint8_t getVolume() {

        return _volume;
    }


    // --------------------------------------------------------
    // STATUS
    // --------------------------------------------------------

    bool isMicrophoneReady() {

        return _microphoneReady;
    }


    bool isSpeakerReady() {

        return _speakerReady;
    }


    bool isRecording() {

        return _recording;
    }


    bool isPlaying() {

        return _playing;
    }


    AudioState getState() {

        return _state;
    }


    uint32_t getLastActivity() {

        return _lastAudioActivity;
    }


    void loop() {

        // Audio operations are handled by readSamples()
        // and writeSamples().
    }


    // --------------------------------------------------------
    // SHUTDOWN
    // --------------------------------------------------------

    void end() {

        stop();


        if (_microphoneReady) {

            i2s_driver_uninstall(MIC1_I2S_PORT);

            _microphoneReady = false;
        }


        if (_speakerReady) {

            digitalWrite(SPEAKER_SD_PIN, LOW);

            i2s_driver_uninstall(SPEAKER_I2S_PORT);

            _speakerReady = false;
        }
    }

};


// ============================================================
// 30. SENSOR MANAGER
// ============================================================

class SensorManager {

private:

    HardwareSerial _radar = HardwareSerial(2);

    SensorData _data;

    uint8_t _touchPin = TOUCH_PIN;

    uint32_t _lastSensorUpdate = 0;

    uint32_t _lastRadarActivity = 0;

    uint8_t _frame[64];

    size_t _frameLength = 0;

    bool _radarReady = false;

    bool _lastTouchState = false;


    // --------------------------------------------------------
    // RADAR FRAME PARSER
    // --------------------------------------------------------

    void processRadarFrame() {

        if (_frameLength < 10) return;


        // LD2410 frame header: F4 F3 F2 F1

        if (
            _frame[0] != 0xF4 ||
            _frame[1] != 0xF3 ||
            _frame[2] != 0xF2 ||
            _frame[3] != 0xF1
        ) {

            return;
        }


        // LD2410 frame footer: F8 F7 F6 F5

        size_t footer = _frameLength - 4;


        if (
            _frame[footer] != 0xF8 ||
            _frame[footer + 1] != 0xF7 ||
            _frame[footer + 2] != 0xF6 ||
            _frame[footer + 3] != 0xF5
        ) {

            return;
        }


        uint16_t dataLength =
            (uint16_t)_frame[4] |
            ((uint16_t)_frame[5] << 8);


        if (dataLength + 10 != _frameLength) {

            return;
        }


        uint8_t dataType = _frame[6];


        // Normal target information frame

        if (dataType != 0x02) {

            return;
        }


        if (dataLength < 13) {

            return;
        }


        // Presence status

        uint8_t targetState = _frame[8];


        _data.presenceDetected =
            (targetState == 1 || targetState == 2);


        _data.movingTarget =
            (targetState == 1 || targetState == 2) &&
            _frame[9] > 0;


        _data.stationaryTarget =
            (targetState == 1 || targetState == 2) &&
            _frame[12] > 0;


        // Moving target distance

        _data.movingDistance =
            (uint16_t)_frame[10] |
            ((uint16_t)_frame[11] << 8);


        // Moving target energy

        _data.movingEnergy = _frame[9];


        // Stationary target distance

        _data.stationaryDistance =
            (uint16_t)_frame[13] |
            ((uint16_t)_frame[14] << 8);


        // Stationary target energy

        _data.stationaryEnergy = _frame[12];


        _data.lastUpdate = millis();

        _lastRadarActivity = millis();

        _data.radarConnected = true;
    }


    // --------------------------------------------------------
    // RADAR SERIAL READER
    // --------------------------------------------------------

    void readRadar() {

        while (_radar.available()) {

            uint8_t value = _radar.read();


            if (_frameLength == 0) {

                if (value != 0xF4) continue;

                _frame[_frameLength++] = value;

                continue;
            }


            if (_frameLength >= sizeof(_frame)) {

                _frameLength = 0;

                continue;
            }


            _frame[_frameLength++] = value;


            if (_frameLength >= 4) {

                if (
                    _frame[1] != 0xF3 ||
                    _frame[2] != 0xF2 ||
                    _frame[3] != 0xF1
                ) {

                    _frameLength = 0;

                    continue;
                }
            }


            if (_frameLength >= 10) {

                size_t footer = _frameLength - 4;


                if (
                    _frame[footer] == 0xF8 &&
                    _frame[footer + 1] == 0xF7 &&
                    _frame[footer + 2] == 0xF6 &&
                    _frame[footer + 3] == 0xF5
                ) {

                    processRadarFrame();

                    _frameLength = 0;
                }
            }
        }
    }


    // --------------------------------------------------------
    // TOUCH READER
    // --------------------------------------------------------

    void readTouch() {

        bool current = digitalRead(_touchPin) == HIGH;

        _data.touchDetected = current;

        _lastTouchState = current;
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        pinMode(_touchPin, INPUT);


        _radar.begin(
            LD2410_BAUD,
            SERIAL_8N1,
            LD2410_RX_PIN,
            LD2410_TX_PIN
        );


        _radarReady = true;

        _lastRadarActivity = millis();

        _data.lastUpdate = millis();


        Serial.println("[Sensors] LD2410C initialized");

        Serial.println("[Sensors] TTP223 initialized");


        return true;
    }


    // --------------------------------------------------------
    // MAIN LOOP
    // --------------------------------------------------------

    void loop() {

        uint32_t now = millis();


        readRadar();

        readTouch();


        if (
            now - _lastSensorUpdate <
            SENSOR_UPDATE_INTERVAL
        ) {

            return;
        }


        _lastSensorUpdate = now;


        if (
            now - _lastRadarActivity >
            RADAR_TIMEOUT
        ) {

            _data.radarConnected = false;

            _data.presenceDetected = false;

            _data.movingTarget = false;

            _data.stationaryTarget = false;

            _data.movingDistance = 0;

            _data.stationaryDistance = 0;

            _data.movingEnergy = 0;

            _data.stationaryEnergy = 0;
        }
    }


    // --------------------------------------------------------
    // SENSOR DATA
    // --------------------------------------------------------

    SensorData getData() {

        return _data;
    }


    bool isPresenceDetected() {

        return _data.presenceDetected;
    }


    bool isTouchDetected() {

        return _data.touchDetected;
    }


    bool isRadarConnected() {

        return _data.radarConnected;
    }


    bool isMoving() {

        return _data.movingTarget;
    }


    bool isStationary() {

        return _data.stationaryTarget;
    }


    // --------------------------------------------------------
    // RESET
    // --------------------------------------------------------

    void reset() {

        _data.presenceDetected = false;

        _data.movingTarget = false;

        _data.stationaryTarget = false;

        _data.movingDistance = 0;

        _data.stationaryDistance = 0;

        _data.movingEnergy = 0;

        _data.stationaryEnergy = 0;
    }

};


// ============================================================
// 31. LIVE AI MANAGER
// ============================================================

class LiveAiManager {

private:

    static LiveAiManager* _activeInstance;
    WebSocketsClient _ws;

    std::vector<LiveProvider> _providers;

    int _activeProviderIndex = -1;

    ConnectionState _connectionState =
        CONNECTION_DISCONNECTED;

    bool _initialized = false;

    String _lastError = "";

    uint32_t _lastConnectionAttempt = 0;

    static void webSocketEventThunk(
        WStype_t type,
        uint8_t* payload,
        size_t length
    ) {
        if (_activeInstance != nullptr) {
            _activeInstance->onWebSocketEvent(type, payload, length);
        }
    }

    void onWebSocketEvent(WStype_t type, uint8_t* payload, size_t length) {
        if (type == WStype_CONNECTED) {
            _connectionState = CONNECTION_CONNECTED;
            _lastError = "";
            Serial.println("[LiveAI] Backend proxy transport connected");

            DynamicJsonDocument setup(1024);
            setup["type"] = "setup";
            setup["model"] = hasActiveProvider()
                ? _providers[_activeProviderIndex].model
                : "";
            String setupText;
            serializeJson(setup, setupText);
            _ws.sendTXT(setupText);
            return;
        }

        if (type == WStype_DISCONNECTED) {
            _connectionState = CONNECTION_DISCONNECTED;
            _lastError = "Live backend connection closed";
            Serial.println("[LiveAI] Backend proxy transport disconnected");
            return;
        }

        if (type == WStype_ERROR) {
            _connectionState = CONNECTION_ERROR;
            _lastError = "Live backend WebSocket error";
            Serial.println("[LiveAI] Backend proxy transport error");
            return;
        }

        if (type == WStype_TEXT && payload != nullptr) {
            String message;
            message.reserve(length);
            for (size_t i = 0; i < length; i++) {
                message += (char)payload[i];
            }
            Serial.printf("[LiveAI] Backend response bytes: %u\n",
                          (unsigned int)length);
        }
    }


    // --------------------------------------------------------
    // PROVIDER VALIDATION
    // --------------------------------------------------------

    bool isValidProvider(const LiveProvider& provider) {

        if (!provider.enabled) return false;

        if (provider.id.length() == 0) return false;

        if (provider.name.length() == 0) return false;

        if (provider.baseUrl.length() == 0) return false;

        if (provider.model.length() == 0) return false;

        return true;
    }


    // --------------------------------------------------------
    // PROVIDER SELECTION
    // --------------------------------------------------------

    int findBestProvider() {

        int bestIndex = -1;

        uint16_t bestPriority = 0;


        for (
            size_t i = 0;
            i < _providers.size();
            i++
        ) {

            const LiveProvider& provider = _providers[i];


            if (!isValidProvider(provider)) {

                continue;
            }


            if (provider.isDefault) {

                return (int)i;
            }


            if (
                bestIndex < 0 ||
                provider.priority > bestPriority
            ) {

                bestIndex = (int)i;

                bestPriority = provider.priority;
            }
        }


        return bestIndex;
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        _initialized = true;

        _connectionState = CONNECTION_DISCONNECTED;

        // Recompute instead of resetting to -1: setProviders() may already
        // have run (see setup() order) and selected the best provider.
        _activeProviderIndex = findBestProvider();

        _lastError = "";

        _activeInstance = this;
        _ws.onEvent(webSocketEventThunk);

        Serial.println("[LiveAI] Manager initialized");


        return true;
    }


    // --------------------------------------------------------
    // PROVIDER MANAGEMENT
    // --------------------------------------------------------

    void setProviders(
        const std::vector<LiveProvider>& providers
    ) {

        _providers.clear();


        for (
            size_t i = 0;
            i < providers.size() &&
            i < MAX_LIVE_PROVIDERS;
            i++
        ) {

            _providers.push_back(providers[i]);
        }


        _activeProviderIndex = findBestProvider();
    }


    bool selectProvider(const String& providerId) {

        for (
            size_t i = 0;
            i < _providers.size();
            i++
        ) {

            if (
                _providers[i].id == providerId &&
                isValidProvider(_providers[i])
            ) {

                _activeProviderIndex = (int)i;

                _connectionState = CONNECTION_DISCONNECTED;

                _lastError = "";

                return true;
            }
        }


        return false;
    }


    bool hasActiveProvider() {

        return (
            _activeProviderIndex >= 0 &&
            _activeProviderIndex < (int)_providers.size()
        );
    }


    LiveProvider getActiveProvider() {

        if (!hasActiveProvider()) {

            return LiveProvider();
        }


        return _providers[_activeProviderIndex];
    }


    std::vector<LiveProvider> getProviders() {

        return _providers;
    }


    // --------------------------------------------------------
    // CONNECTION STATUS
    // --------------------------------------------------------

    ConnectionState getState() {

        return _connectionState;
    }


    String getLastError() {

        return _lastError;
    }


    bool isReady() {

        return _initialized && hasActiveProvider();
    }


    // --------------------------------------------------------
    // REALTIME CAPABILITY CHECK
    // --------------------------------------------------------

    bool supportsRealtimeAudio() {

        if (!hasActiveProvider()) return false;


        const LiveProvider& provider =
            _providers[_activeProviderIndex];


        return (
            provider.supportsRealtime &&
            provider.supportsAudioInput &&
            provider.supportsAudioOutput
        );
    }


    // --------------------------------------------------------
    // CONNECTION PREPARATION
    // --------------------------------------------------------

    bool prepareConnection() {

        if (!_initialized) {

            _lastError = "Live AI manager not initialized";

            return false;
        }


        if (!hasActiveProvider()) {

            _activeProviderIndex = findBestProvider();
        }


        if (!hasActiveProvider()) {

            _connectionState = CONNECTION_ERROR;

            _lastError = "No valid Live AI provider configured";

            return false;
        }


        if (!WiFi.isConnected()) {

            _connectionState = CONNECTION_DISCONNECTED;

            _lastError = "WiFi is disconnected";

            return false;
        }


        if (!supportsRealtimeAudio()) {

            _connectionState = CONNECTION_ERROR;

            _lastError =
                "Provider realtime audio adapter is not implemented";

            return false;
        }


        _connectionState = CONNECTION_CONNECTING;

        _lastConnectionAttempt = millis();

        _lastError = "";

        const LiveProvider& provider =
            _providers[_activeProviderIndex];

        if (provider.baseUrl.length() == 0) {
            _connectionState = CONNECTION_ERROR;
            _lastError = "Live backend URL is missing";
            return false;
        }

        HTTPClient http;
        String sessionUrl = provider.baseUrl;
        sessionUrl.trim();
        while (sessionUrl.endsWith("/")) {
            sessionUrl.remove(sessionUrl.length() - 1);
        }
        sessionUrl += "/api/live/session";

        WiFiClientSecure secureClient;
        secureClient.setInsecure();

        bool sessionOk = false;
        String wsUrl;
        if (sessionUrl.startsWith("https://")) {
            http.begin(secureClient, sessionUrl);
        } else {
            http.begin(sessionUrl);
        }
        http.addHeader("Content-Type", "application/json");
        int code = http.POST("{\"provider\":\"gemini\"}");
        if (code >= 200 && code < 300) {
            String body = http.getString();
            DynamicJsonDocument response(1024);
            if (!deserializeJson(response, body) &&
                (bool)(response["success"] | false)) {
                String token = response["session"] | "";
                if (token.length() > 0) {
                    wsUrl = provider.baseUrl;
                    wsUrl.trim();
                    while (wsUrl.endsWith("/")) {
                        wsUrl.remove(wsUrl.length() - 1);
                    }
                    if (wsUrl.startsWith("https://")) {
                        wsUrl = "wss://" + wsUrl.substring(8);
                    } else if (wsUrl.startsWith("http://")) {
                        wsUrl = "ws://" + wsUrl.substring(7);
                    }
                    wsUrl += "/live?session=" + token;
                    sessionOk = true;
                }
            }
            if (!sessionOk) {
                _lastError = "Live backend returned an invalid session";
            }
        } else {
            _lastError = "Live session request failed: " + String(code);
        }
        http.end();

        if (!sessionOk) {
            _connectionState = CONNECTION_ERROR;
            return false;
        }

        if (wsUrl.startsWith("wss://")) {
            String rest = wsUrl.substring(6);
            int slash = rest.indexOf('/');
            String host = slash < 0 ? rest : rest.substring(0, slash);
            String path = slash < 0 ? "/" : rest.substring(slash);
            int port = 443;
            int colon = host.indexOf(':');
            if (colon > 0) {
                port = host.substring(colon + 1).toInt();
                host = host.substring(0, colon);
            }
            _ws.beginSSL(host, port, path);
        } else if (wsUrl.startsWith("ws://")) {
            String rest = wsUrl.substring(5);
            int slash = rest.indexOf('/');
            String host = slash < 0 ? rest : rest.substring(0, slash);
            String path = slash < 0 ? "/" : rest.substring(slash);
            int colon = host.indexOf(':');
            int port = 80;
            if (colon > 0) {
                port = host.substring(colon + 1).toInt();
                host = host.substring(0, colon);
            }
            _ws.begin(host, port, path);
        } else {
            _connectionState = CONNECTION_ERROR;
            _lastError = "Unsupported Live backend URL";
            return false;
        }

        return true;
    }


    // --------------------------------------------------------
    // LOOP
    // --------------------------------------------------------

    void loop() {
        _ws.loop();
    }


    // --------------------------------------------------------
    // SHUTDOWN
    // --------------------------------------------------------

    void disconnect() {
        _ws.disconnect();
        _connectionState = CONNECTION_DISCONNECTED;

        _lastError = "";
    }

};

LiveAiManager* LiveAiManager::_activeInstance = nullptr;

// ============================================================
// END OF PART 3
// ============================================================


// ============================================================
// TOKML AI SMART - FIRMWARE v3.0.2
// PART 4 OF 6
// ChatManager + HomeManager
// ============================================================


// ============================================================
// 32. CHAT MANAGER
// ============================================================

class ChatManager {

private:

    std::vector<ChatProvider> _providers;

    std::vector<ChatMessage> _history;

    int _activeProviderIndex = -1;

    bool _initialized = false;

    bool _busy = false;

    String _lastError = "";

    uint32_t _lastRequestTime = 0;


    // --------------------------------------------------------
    // PROVIDER VALIDATION
    // --------------------------------------------------------

    bool isValidProvider(const ChatProvider& provider) {

        if (!provider.enabled) return false;

        if (provider.id.length() == 0) return false;

        if (provider.baseUrl.length() == 0) return false;

        if (provider.apiKey.length() == 0) return false;

        if (provider.model.length() == 0) return false;

        return true;
    }


    // --------------------------------------------------------
    // PROVIDER SELECTION
    // --------------------------------------------------------

    int findBestProvider() {

        int bestIndex = -1;

        uint16_t bestPriority = 0;

        for (size_t i = 0; i < _providers.size(); i++) {

            const ChatProvider& provider = _providers[i];

            if (!isValidProvider(provider)) continue;

            if (provider.isDefault) {

                return (int)i;
            }

            if (
                bestIndex < 0 ||
                provider.priority > bestPriority
            ) {

                bestIndex = (int)i;

                bestPriority = provider.priority;
            }
        }

        return bestIndex;
    }


    // --------------------------------------------------------
    // API URL BUILDER
    // --------------------------------------------------------

    String buildChatUrl(const String& baseUrl) {

        String url = baseUrl;

        while (url.endsWith("/")) {

            url.remove(url.length() - 1);
        }

        if (url.endsWith("/chat/completions")) {

            return url;
        }

        if (url.endsWith("/v1")) {

            return url + "/chat/completions";
        }

        return url + "/v1/chat/completions";
    }


    // --------------------------------------------------------
    // HTTP REQUEST
    // --------------------------------------------------------

    bool performRequest(
        ChatProvider& provider,
        const String& payload,
        String& response
    ) {

        HTTPClient http;

        WiFiClient plainClient;

        WiFiClientSecure secureClient;

        String url = buildChatUrl(provider.baseUrl);

        bool https = url.startsWith("https://");

        if (!WiFi.isConnected()) {

            _lastError = "WiFi disconnected";

            return false;
        }


        bool started = false;

        if (https) {

            // Temporary compatibility mode.
            // Production deployment should use CA validation.

            secureClient.setInsecure();

            started = http.begin(secureClient, url);

        } else {

            started = http.begin(plainClient, url);
        }


        if (!started) {

            _lastError = "HTTP initialization failed";

            return false;
        }


        http.setTimeout(provider.timeout);

        http.addHeader(
            "Content-Type",
            "application/json"
        );

        http.addHeader(
            "Authorization",
            "Bearer " + provider.apiKey
        );


        if (provider.organization.length() > 0) {

            http.addHeader(
                "OpenAI-Organization",
                provider.organization
            );
        }


        int httpCode = http.POST(payload);

        if (httpCode <= 0) {

            _lastError = http.errorToString(httpCode);

            http.end();

            return false;
        }


        response = http.getString();

        http.end();


        if (httpCode < 200 || httpCode >= 300) {

            _lastError =
                "Provider HTTP error: " +
                String(httpCode);

            return false;
        }


        return true;
    }


    // --------------------------------------------------------
    // MESSAGE HISTORY
    // --------------------------------------------------------

    void addHistory(
        MessageRole role,
        const String& content,
        const String& providerId = "",
        const String& model = ""
    ) {

        ChatMessage message;

        message.id = String(millis());

        message.role = role;

        message.content = content;

        message.timestamp = String(millis());

        message.providerId = providerId;

        message.model = model;


        _history.push_back(message);


        while (_history.size() > MAX_CHAT_HISTORY) {

            _history.erase(_history.begin());
        }
    }


    // --------------------------------------------------------
    // BUILD REQUEST
    // --------------------------------------------------------

    String buildPayload(
        const String& userMessage,
        const PersonalitySettings& personality,
        const String& model
    ) {

        DynamicJsonDocument doc(24576);

        // REQUIRED: OpenAI-compatible APIs reject requests without "model".
        // (The original code never set it, so every chat request failed.)
        doc["model"] = model;

        JsonArray messages = doc.createNestedArray("messages");

        if (personality.systemPrompt.length() > 0) {

            JsonObject system = messages.createNestedObject();

            system["role"] = "system";

            system["content"] = personality.systemPrompt;
        }


        for (size_t i = 0; i < _history.size(); i++) {

            const ChatMessage& item = _history[i];

            if (item.role == ROLE_TOOL) continue;

            JsonObject entry = messages.createNestedObject();

            if (item.role == ROLE_SYSTEM) {

                entry["role"] = "system";

            } else if (item.role == ROLE_ASSISTANT) {

                entry["role"] = "assistant";

            } else {

                entry["role"] = "user";
            }

            entry["content"] = item.content;
        }


        JsonObject user = messages.createNestedObject();

        user["role"] = "user";

        user["content"] = userMessage;


        doc["temperature"] = personality.temperature;

        doc["stream"] = false;


        String payload;

        serializeJson(doc, payload);

        return payload;
    }


    // --------------------------------------------------------
    // RESPONSE PARSER
    // --------------------------------------------------------

    bool parseResponse(
        const String& raw,
        String& answer
    ) {

        DynamicJsonDocument doc(16384);

        DeserializationError error =
            deserializeJson(doc, raw);


        if (error) {

            _lastError = "Invalid JSON response";

            return false;
        }


        JsonVariantConst content =
            doc["choices"][0]["message"]["content"];


        if (content.is<const char*>()) {

            answer = content.as<String>();

        } else {

            _lastError = "Provider response missing message content";

            return false;
        }


        if (answer.length() == 0) {

            _lastError = "Empty AI response";

            return false;
        }


        return true;
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        _initialized = true;

        _busy = false;

        _lastError = "";

        _history.clear();

        // Recompute instead of resetting to -1 (setProviders() runs before
        // begin() in setup(); the old reset silently dropped the selection).
        _activeProviderIndex = findBestProvider();


        Serial.println("[Chat] Manager initialized");

        return true;
    }


    // --------------------------------------------------------
    // PROVIDER MANAGEMENT
    // --------------------------------------------------------

    void setProviders(
        const std::vector<ChatProvider>& providers
    ) {

        _providers.clear();

        for (
            size_t i = 0;
            i < providers.size() &&
            i < MAX_CHAT_PROVIDERS;
            i++
        ) {

            _providers.push_back(providers[i]);
        }

        _activeProviderIndex = findBestProvider();
    }


    bool addProvider(const ChatProvider& provider) {

        if (_providers.size() >= MAX_CHAT_PROVIDERS) {

            _lastError = "Maximum providers reached";

            return false;
        }

        if (provider.id.length() == 0) {

            _lastError = "Provider ID is required";

            return false;
        }

        for (const auto& existing : _providers) {

            if (existing.id == provider.id) {

                _lastError = "Provider ID already exists";

                return false;
            }
        }

        _providers.push_back(provider);

        if (_activeProviderIndex < 0) {

            _activeProviderIndex = findBestProvider();
        }

        return true;
    }


    bool removeProvider(const String& providerId) {

        for (size_t i = 0; i < _providers.size(); i++) {

            if (_providers[i].id == providerId) {

                _providers.erase(
                    _providers.begin() + i
                );

                _activeProviderIndex = findBestProvider();

                return true;
            }
        }

        return false;
    }


    bool selectProvider(const String& providerId) {

        for (size_t i = 0; i < _providers.size(); i++) {

            if (
                _providers[i].id == providerId &&
                isValidProvider(_providers[i])
            ) {

                _activeProviderIndex = (int)i;

                _lastError = "";

                return true;
            }
        }

        _lastError = "Provider not found or disabled";

        return false;
    }


    bool hasActiveProvider() {

        return (
            _activeProviderIndex >= 0 &&
            _activeProviderIndex < (int)_providers.size()
        );
    }


    ChatProvider getActiveProvider() {

        if (!hasActiveProvider()) {

            return ChatProvider();
        }

        return _providers[_activeProviderIndex];
    }


    std::vector<ChatProvider> getProviders() {

        return _providers;
    }


    // --------------------------------------------------------
    // SEND MESSAGE
    // --------------------------------------------------------

    ChatResult sendMessage(
        const String& message,
        const PersonalitySettings& personality
    ) {

        ChatResult result;

        if (!_initialized) {

            result.error = "Chat manager not initialized";

            return result;
        }


        if (_busy) {

            result.error = "Chat manager is busy";

            return result;
        }


        if (message.length() == 0) {

            result.error = "Empty message";

            return result;
        }


        if (!WiFi.isConnected()) {

            result.error = "WiFi disconnected";

            return result;
        }


        if (!hasActiveProvider()) {

            _activeProviderIndex = findBestProvider();
        }


        if (!hasActiveProvider()) {

            result.error = "No active AI provider";

            return result;
        }


        _busy = true;

        uint32_t startedAt = millis();


        ChatProvider& provider =
            _providers[_activeProviderIndex];


        // NOTE: do NOT addHistory() here. buildPayload() already appends
        // the current user message at the end; adding it to history first
        // sent the same user message twice. History is updated after the
        // request below.
        String payload = buildPayload(
            message,
            personality,
            provider.model
        );


        String rawResponse;

        bool success = performRequest(
            provider,
            payload,
            rawResponse
        );


        addHistory(
            ROLE_USER,
            message,
            provider.id,
            provider.model
        );


        if (success) {

            String answer;

            if (parseResponse(rawResponse, answer)) {

                result.success = true;

                result.response = answer;

                result.providerId = provider.id;

                result.model = provider.model;


                addHistory(
                    ROLE_ASSISTANT,
                    answer,
                    provider.id,
                    provider.model
                );


                provider.totalRequests++;

            } else {

                result.error = _lastError;

                provider.failedRequests++;
            }

        } else {

            result.error = _lastError;

            provider.failedRequests++;
        }


        result.responseTime = millis() - startedAt;

        _lastRequestTime = millis();

        _busy = false;


        return result;
    }


    // --------------------------------------------------------
    // CHAT HISTORY
    // --------------------------------------------------------

    std::vector<ChatMessage> getHistory() {

        return _history;
    }


    size_t getHistoryCount() {

        return _history.size();
    }


    void clearHistory() {

        _history.clear();
    }


    void setSystemMessage(const String& message) {

        ChatMessage item;

        item.role = ROLE_SYSTEM;

        item.content = message;

        _history.insert(
            _history.begin(),
            item
        );

        while (_history.size() > MAX_CHAT_HISTORY) {

            _history.erase(_history.begin() + 1);
        }
    }


    // --------------------------------------------------------
    // STATUS
    // --------------------------------------------------------

    bool isBusy() {

        return _busy;
    }


    String getLastError() {

        return _lastError;
    }


    uint32_t getLastRequestTime() {

        return _lastRequestTime;
    }


    void loop() {

        // Synchronous HTTP requests are processed
        // by sendMessage().
    }

};


// ============================================================
// 33. HOME MANAGER
// ============================================================

class HomeManager {

private:

    std::vector<HomeServer> _servers;

    int _activeServerIndex = -1;

    bool _initialized = false;

    bool _busy = false;

    String _lastError = "";


    // --------------------------------------------------------
    // SERVER VALIDATION
    // --------------------------------------------------------

    bool isValidServer(const HomeServer& server) {

        if (!server.enabled) return false;

        if (server.baseUrl.length() == 0) return false;

        if (server.apiKey.length() == 0) return false;

        return true;
    }


    // --------------------------------------------------------
    // SERVER SELECTION
    // --------------------------------------------------------

    int findBestServer() {

        for (size_t i = 0; i < _servers.size(); i++) {

            if (
                isValidServer(_servers[i]) &&
                _servers[i].isDefault
            ) {

                return (int)i;
            }
        }


        for (size_t i = 0; i < _servers.size(); i++) {

            if (isValidServer(_servers[i])) {

                return (int)i;
            }
        }


        return -1;
    }


    // --------------------------------------------------------
    // URL BUILDER
    // --------------------------------------------------------

    String buildServerUrl(
        const HomeServer& server,
        const String& endpoint
    ) {

        String base = server.baseUrl;

        while (base.endsWith("/")) {

            base.remove(base.length() - 1);
        }

        String path = endpoint;

        if (!path.startsWith("/")) {

            path = "/" + path;
        }

        return base + path;
    }


    // --------------------------------------------------------
    // HTTP REQUEST
    // --------------------------------------------------------

    bool requestServer(
        const String& method,
        const String& endpoint,
        const String& payload,
        String& response
    ) {

        if (!hasActiveServer()) {

            _lastError = "No active home server";

            return false;
        }


        HomeServer& server =
            _servers[_activeServerIndex];


        String url = buildServerUrl(
            server,
            endpoint
        );


        HTTPClient http;

        WiFiClient plainClient;

        WiFiClientSecure secureClient;


        bool started = false;

        if (url.startsWith("https://")) {

            // Temporary compatibility mode.
            // Production deployment should validate the server CA.

            secureClient.setInsecure();

            started = http.begin(
                secureClient,
                url
            );

        } else {

            started = http.begin(
                plainClient,
                url
            );
        }


        if (!started) {

            _lastError = "Home server HTTP initialization failed";

            return false;
        }


        http.setTimeout(10000);


        http.addHeader(
            "Authorization",
            "Bearer " + server.apiKey
        );

        http.addHeader(
            "Content-Type",
            "application/json"
        );


        int code = -1;


        if (method == "GET") {

            code = http.GET();

        } else if (method == "POST") {

            code = http.POST(payload);

        } else if (method == "PUT") {

            code = http.PUT(payload);

        } else if (method == "DELETE") {

            code = http.sendRequest("DELETE", payload);  // ESP32 HTTPClient: sendRequest(method, payload)
        }


        if (code > 0) {

            response = http.getString();
        }


        http.end();


        if (code < 200 || code >= 300) {

            _lastError =
                "Home server HTTP error: " +
                String(code);

            return false;
        }


        server.lastConnection = millis();

        server.lastError = "";

        return true;
    }


public:

    // --------------------------------------------------------
    // INITIALIZATION
    // --------------------------------------------------------

    bool begin() {

        _initialized = true;

        _busy = false;

        _lastError = "";

        // Recompute instead of resetting to -1 (setServers() runs before
        // begin() in setup(); executeAction() does not re-find a server,
        // so the old reset broke every home action after boot).
        _activeServerIndex = findBestServer();


        Serial.println("[Home] Manager initialized");

        return true;
    }


    // --------------------------------------------------------
    // SERVER MANAGEMENT
    // --------------------------------------------------------

    void setServers(
        const std::vector<HomeServer>& servers
    ) {

        _servers.clear();

        for (
            size_t i = 0;
            i < servers.size() &&
            i < MAX_SERVERS;
            i++
        ) {

            _servers.push_back(servers[i]);
        }

        _activeServerIndex = findBestServer();
    }


    bool addServer(const HomeServer& server) {

        if (_servers.size() >= MAX_SERVERS) {

            _lastError = "Maximum servers reached";

            return false;
        }


        if (server.id.length() == 0) {

            _lastError = "Server ID required";

            return false;
        }


        for (const auto& existing : _servers) {

            if (existing.id == server.id) {

                _lastError = "Server already exists";

                return false;
            }
        }


        _servers.push_back(server);

        _activeServerIndex = findBestServer();

        return true;
    }


    bool removeServer(const String& serverId) {

        for (size_t i = 0; i < _servers.size(); i++) {

            if (_servers[i].id == serverId) {

                _servers.erase(
                    _servers.begin() + i
                );

                _activeServerIndex = findBestServer();

                return true;
            }
        }

        return false;
    }


    bool selectServer(const String& serverId) {

        for (size_t i = 0; i < _servers.size(); i++) {

            if (
                _servers[i].id == serverId &&
                isValidServer(_servers[i])
            ) {

                _activeServerIndex = (int)i;

                return true;
            }
        }

        _lastError = "Server not found or disabled";

        return false;
    }


    bool hasActiveServer() {

        return (
            _activeServerIndex >= 0 &&
            _activeServerIndex < (int)_servers.size()
        );
    }


    HomeServer getActiveServer() {

        if (!hasActiveServer()) {

            return HomeServer();
        }

        return _servers[_activeServerIndex];
    }


    std::vector<HomeServer> getServers() {

        return _servers;
    }


    // --------------------------------------------------------
    // HOME ASSISTANT STATUS
    // --------------------------------------------------------

    bool checkConnection() {

        if (!hasActiveServer()) {

            _lastError = "No active server";

            return false;
        }


        String response;

        return requestServer(
            "GET",
            "/api/",
            "",
            response
        );
    }


    // --------------------------------------------------------
    // HOME ASSISTANT SERVICE CALL
    // --------------------------------------------------------

    HomeActionResult executeAction(
        const String& domain,
        const String& service,
        const String& entityId
    ) {

        HomeActionResult result;


        if (!_initialized) {

            result.error = "Home manager not initialized";

            return result;
        }


        if (_busy) {

            result.error = "Home manager is busy";

            return result;
        }


        if (
            domain.length() == 0 ||
            service.length() == 0 ||
            entityId.length() == 0
        ) {

            result.error = "Invalid action parameters";

            return result;
        }


        if (!hasActiveServer()) {

            result.error = "No active server";

            return result;
        }


        _busy = true;


        DynamicJsonDocument doc(1024);

        JsonObject data = doc.to<JsonObject>();

        data["entity_id"] = entityId;


        String payload;

        serializeJson(doc, payload);


        String endpoint =
            "/api/services/" +
            domain +
            "/" +
            service;


        String response;


        bool success = requestServer(
            "POST",
            endpoint,
            payload,
            response
        );


        result.success = success;

        result.action = domain + "." + service;

        result.entityId = entityId;


        if (success) {

            result.message = "Action executed";

            result.response = response;

        } else {

            result.error = _lastError;
        }


        _busy = false;


        return result;
    }


    // --------------------------------------------------------
    // LIGHT CONTROL
    // --------------------------------------------------------

    HomeActionResult turnOn(const String& entityId) {

        return executeAction(
            "light",
            "turn_on",
            entityId
        );
    }


    HomeActionResult turnOff(const String& entityId) {

        return executeAction(
            "light",
            "turn_off",
            entityId
        );
    }


    // --------------------------------------------------------
    // SWITCH CONTROL
    // --------------------------------------------------------

    HomeActionResult switchOn(const String& entityId) {

        return executeAction(
            "switch",
            "turn_on",
            entityId
        );
    }


    HomeActionResult switchOff(const String& entityId) {

        return executeAction(
            "switch",
            "turn_off",
            entityId
        );
    }


    // --------------------------------------------------------
    // STATUS
    // --------------------------------------------------------

    bool isBusy() {

        return _busy;
    }


    String getLastError() {

        return _lastError;
    }


    void loop() {

        // Home Assistant requests are processed
        // by the corresponding action methods.
    }

};


// ============================================================
// END OF PART 4
// ============================================================


// ============================================================
// TOKML AI SMART - PART 5/6
// WebServer Manager + REST API + WebSocket + Authentication
// Target: ESP32-WROOM-32 / 4MB Flash / No PSRAM
// ============================================================

static unsigned long lastTouchActivity = 0;

class WebServerMgr {
private:

    // The WebSocketsServer API expects a plain callback function on some
    // library versions; keep the instance trampoline instead of passing a
    // capturing lambda that may fail to convert to the callback typedef.
    static WebServerMgr* _activeInstance;

    static void webSocketEventThunk(
        uint8_t client,
        WStype_t type,
        uint8_t* payload,
        size_t length
    ) {
        if (_activeInstance != nullptr) {
            _activeInstance->onWebSocketEvent(
                client,
                type,
                payload,
                length
            );
        }
    }

    WebServer _server{HTTP_PORT};
    WebSocketsServer _ws{WEBSOCKET_PORT};

    StorageManager* _storage = nullptr;
    WifiManager* _wifi = nullptr;
    DisplayManager* _display = nullptr;
    AudioManager* _audio = nullptr;
    SensorManager* _sensor = nullptr;
    LiveAiManager* _liveAi = nullptr;
    ChatManager* _chat = nullptr;
    HomeManager* _home = nullptr;

    DeviceSettings* _settings = nullptr;
    SystemStatus* _systemStatus = nullptr;
    SensorData* _sensorData = nullptr;

    
    bool _started = false;
    

    unsigned long _lastBroadcast = 0;
    unsigned long _lastActivity = 0;

    static const unsigned long BROADCAST_INTERVAL = 2000;

    // Username/password login (no API token in the UI).
    // REST APIs require the HttpOnly TOKML_SESSION cookie issued by login.
    bool _wsAuthenticated[WS_AUTH_SLOTS] = {false};

    // One bounded, random browser session. Cookie is HttpOnly and expires
    // after eight hours; any successful login rotates the prior session.
    String _sessionToken;
    uint32_t _sessionLastActivity = 0;
    static const uint32_t SESSION_TTL_MS = 8UL * 60UL * 60UL * 1000UL;

    const char* headerKeys[1] = {"Cookie"};

    // --------------------------------------------------------
    // CORS
    // --------------------------------------------------------

    void addCorsHeaders() {
        _server.sendHeader("Access-Control-Allow-Origin", "*");
        _server.sendHeader(
            "Access-Control-Allow-Methods",
            "GET, POST, PUT, DELETE, OPTIONS"
        );
        _server.sendHeader(
            "Access-Control-Allow-Headers",
            "Content-Type, Authorization, X-API-Key"
        );
    }

    void sendJson(int code, JsonDocument& doc) {
        String output;
        serializeJson(doc, output);

        addCorsHeaders();

        _server.send(
            code,
            "application/json; charset=utf-8",
            output
        );
    }

    void sendError(int code, const String& message) {
        DynamicJsonDocument doc(512);

        doc["success"] = false;
        doc["error"] = message;

        sendJson(code, doc);
    }

    // --------------------------------------------------------
    // Authentication
    // --------------------------------------------------------

    bool checkCredentials(const String& username, const String& password) {

        return username == String(WEB_USERNAME) && password == String(WEB_PASSWORD);
    }


    bool checkAuth() {
        if (_sessionToken.length() == 0 ||
            (uint32_t)(millis() - _sessionLastActivity) >= SESSION_TTL_MS) {
            Serial.println("[AUTH] checkAuth: no active session or session expired");
            _sessionToken = "";
            return false;
        }
        String cookie = _server.header("Cookie");
        String key = "TOKML_SESSION=";
        int start = cookie.indexOf(key);
        if (start < 0) {
            Serial.println("[AUTH] checkAuth: Cookie header missing TOKML_SESSION");
            return false;
        }
        start += key.length();
        int end = cookie.indexOf(';', start);
        String supplied = end < 0 ? cookie.substring(start) : cookie.substring(start, end);
        if (supplied != _sessionToken) {
            Serial.println("[AUTH] checkAuth: session token mismatch");
            return false;
        }
        _sessionLastActivity = millis();
        Serial.println("[AUTH] checkAuth: session accepted");
        return true;
    }

    String createSessionToken() {
        char token[33];
        snprintf(token, sizeof(token), "%08lx%08lx%08lx%08lx",
                 (unsigned long)esp_random(), (unsigned long)esp_random(),
                 (unsigned long)esp_random(), (unsigned long)esp_random());
        _sessionToken = token;
        _sessionLastActivity = millis();
        return _sessionToken;
    }


    bool requireAuth() {

        if (checkAuth()) {

            return true;
        }

        sendError(401, "Unauthorized");

        return false;
    }

    // --------------------------------------------------------
    // WebSocket authentication
    // --------------------------------------------------------

    void onWebSocketEvent(
        uint8_t client,
        WStype_t type,
        uint8_t* payload,
        size_t length
    ) {

        if (client >= WS_AUTH_SLOTS) return;

        if (type == WStype_DISCONNECTED) {

            _wsAuthenticated[client] = false;

            return;
        }

        if (type == WStype_CONNECTED) {

            _wsAuthenticated[client] = false;

            _ws.sendTXT(
                client,
                "{\"type\":\"auth_required\"}"
            );

            return;
        }

        if (type == WStype_TEXT) {

            String message;

            if (payload != nullptr) {

                message.reserve(length);

                for (size_t i = 0; i < length; i++) {

                    message += (char)payload[i];
                }
            }

            DynamicJsonDocument doc(512);

            if (deserializeJson(doc, message)) {

                return;
            }

            String action = doc["action"] | "";

            if (action == "auth") {

                String wsUser = doc["username"] | "";
                String wsPass = doc["password"] | "";

                if (checkCredentials(wsUser, wsPass)) {

                    _wsAuthenticated[client] = true;

                    _ws.sendTXT(
                        client,
                        "{\"type\":\"authenticated\",\"success\":true}"
                    );

                } else {

                    _wsAuthenticated[client] = false;

                    _ws.sendTXT(
                        client,
                        "{\"type\":\"authenticated\",\"success\":false}"
                    );

                    _ws.disconnect(client);
                }

                return;
            }

            // All other WebSocket messages require authentication first.
            if (!_wsAuthenticated[client]) {

                _ws.sendTXT(
                    client,
                    "{\"type\":\"error\",\"error\":\"unauthenticated\"}"
                );

                _ws.disconnect(client);

                return;
            }

            // Authenticated WebSocket commands can be added here.
        }
    }

    // --------------------------------------------------------
    // Root Web Interface
    // --------------------------------------------------------

    static const char INDEX_HTML[];

    void handleRoot() {
        _server.send_P(
            200,
            "text/html; charset=utf-8",
            INDEX_HTML
        );
    }

    // --------------------------------------------------------
    // OPTIONS
    // --------------------------------------------------------

    void handleOptions() {
        addCorsHeaders();
        _server.send(204);
    }

    // --------------------------------------------------------
    // Health API
    // --------------------------------------------------------

    void handleHealth() {
        DynamicJsonDocument doc(512);

        doc["success"] = true;
        doc["device"] = "TOKML AI SMART";
        doc["firmware"] = "3.0.2";
        doc["status"] = "online";
        doc["uptime"] = millis() / 1000;
        doc["freeHeap"] = ESP.getFreeHeap();
        doc["freeSketchSpace"] = ESP.getFreeSketchSpace();

        sendJson(200, doc);
    }

    // --------------------------------------------------------
    // System API
    // --------------------------------------------------------

    void handleSystem() {

        if (!requireAuth()) return;
         

         DynamicJsonDocument doc(1024);

        doc["success"] = true;
        doc["device"] = "TOKML AI SMART";
        doc["firmware"] = "3.0.2";

        doc["uptime"] = millis() / 1000;
        doc["freeHeap"] = ESP.getFreeHeap();
        doc["minimumFreeHeap"] = ESP.getMinFreeHeap();

        doc["chipModel"] = ESP.getChipModel();
        doc["chipRevision"] = ESP.getChipRevision();
        doc["cpuFrequency"] = ESP.getCpuFreqMHz();
        doc["flashSize"] = ESP.getFlashChipSize();

        doc["wifiConnected"] = _wifi->isConnected();
        doc["wifiState"] = (int)_wifi->getState();
        doc["wifiIP"] = _wifi->getLocalIP();
        doc["apIP"] = _wifi->getAccessPointIP();
        doc["routerIP"] = _wifi->getRouterIP();

        doc["audioRecording"] = _audio->isRecording();
        doc["audioPlaying"] = _audio->isPlaying();

        doc["storageTotal"] = _storage->getTotalBytes();
        doc["storageUsed"] = _storage->getUsedBytes();

        sendJson(200, doc);

    }

    // --------------------------------------------------------
    // Settings API
    // --------------------------------------------------------

    void handleGetSettings() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        doc["success"] = true;

        // لا نعيد كلمات المرور أو مفاتيح API أبداً.
        doc["wifiConnected"] = _wifi->isConnected();
        doc["wifiSSID"] = _wifi->getSSID();
        doc["wifiIP"] = _wifi->getLocalIP();
        doc["apIP"] = _wifi->getAccessPointIP();
        doc["routerIP"] = _wifi->getRouterIP();

        doc["freeHeap"] = ESP.getFreeHeap();
        doc["uptime"] = millis() / 1000;

        if (_settings != nullptr) {

            doc["deviceName"] = _settings->deviceName;
            doc["firmwareVersion"] = _settings->firmwareVersion;
            doc["setupCompleted"] = _settings->setupCompleted;
            doc["debugMode"] = _settings->debugMode;
            doc["enableAuthentication"] = _settings->enableAuthentication;

            JsonObject personality = doc.createNestedObject("personality");
            personality["name"] = _settings->personality.name;
            personality["description"] = _settings->personality.description;
            personality["language"] = _settings->personality.language;
            personality["systemPrompt"] = _settings->personality.systemPrompt;
            personality["wakeWord"] = _settings->personality.wakeWord;
            personality["usePersonality"] = _settings->personality.usePersonality;
            personality["friendlyMode"] = _settings->personality.friendlyMode;
            personality["allowHumor"] = _settings->personality.allowHumor;
            personality["conciseResponses"] = _settings->personality.conciseResponses;
            personality["temperature"] = _settings->personality.temperature;
            personality["voiceGender"] = _settings->personality.voiceGender;
            personality["voicePreset"] = _settings->personality.voicePreset;
            personality["eyeColor"] = "#67e8f9";
            personality["lightColor"] = "#a78bfa";
            personality["mouthShape"] = "smile";

            JsonObject audio = doc.createNestedObject("audio");
            audio["microphoneEnabled"] = _settings->audio.microphoneEnabled;
            audio["speakerEnabled"] = _settings->audio.speakerEnabled;
            audio["voiceResponseEnabled"] = _settings->audio.voiceResponseEnabled;
            audio["wakeWordEnabled"] = _settings->audio.wakeWordEnabled;
            audio["volume"] = _settings->audio.volume;
            audio["microphoneGain"] = _settings->audio.microphoneGain;
            audio["vadThreshold"] = _settings->audio.vadThreshold;
            audio["sleepTimeout"] = _settings->audio.sleepTimeout;

            JsonObject wifi = doc.createNestedObject("wifi");
            wifi["ssid"] = _settings->wifi.ssid;
            wifi["enabled"] = _settings->wifi.enabled;
            wifi["autoConnect"] = _settings->wifi.autoConnect;
            wifi["apEnabled"] = _settings->wifi.apEnabled;
            wifi["apSSID"] = _settings->wifi.apSSID;
            wifi["useStaticIP"] = _settings->wifi.useStaticIP;
            wifi["ipAddress"] = _settings->wifi.ipAddress;
            wifi["gateway"] = _settings->wifi.gateway;
            wifi["subnet"] = _settings->wifi.subnet;
            wifi["dns1"] = _settings->wifi.dns1;
            wifi["dns2"] = _settings->wifi.dns2;
            // wifi.password is intentionally never returned.
        }

        sendJson(200, doc);
    }  


    void handleUpdateSettings() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        DeserializationError error =
            deserializeJson(doc, _server.arg("plain"));

        if (error) {

            sendError(400, "Invalid JSON");
            return;
        }

        if (_settings == nullptr || _storage == nullptr) {

            sendError(500, "Server not initialized");
            return;
        }

        if (!doc["deviceName"].isNull()) {

            _settings->deviceName = doc["deviceName"] | _settings->deviceName;
        }

        JsonObjectConst personality = doc["personality"];

        if (!personality.isNull()) {

            _settings->personality.name = personality["name"] | _settings->personality.name;
            _settings->personality.description = personality["description"] | _settings->personality.description;
            _settings->personality.language = personality["language"] | _settings->personality.language;
            _settings->personality.systemPrompt = personality["systemPrompt"] | _settings->personality.systemPrompt;
            _settings->personality.wakeWord = personality["wakeWord"] | _settings->personality.wakeWord;
            _settings->personality.usePersonality = personality["usePersonality"] | _settings->personality.usePersonality;
            _settings->personality.friendlyMode = personality["friendlyMode"] | _settings->personality.friendlyMode;
            _settings->personality.allowHumor = personality["allowHumor"] | _settings->personality.allowHumor;
            _settings->personality.conciseResponses = personality["conciseResponses"] | _settings->personality.conciseResponses;
            _settings->personality.temperature = personality["temperature"] | _settings->personality.temperature;
            _settings->personality.voiceGender = personality["voiceGender"] | _settings->personality.voiceGender;
            _settings->personality.voicePreset = personality["voicePreset"] | _settings->personality.voicePreset;
        }

        JsonObjectConst audio = doc["audio"];

        if (!audio.isNull()) {

            _settings->audio.volume = audio["volume"] | _settings->audio.volume;
            _settings->audio.microphoneGain = audio["microphoneGain"] | _settings->audio.microphoneGain;
            _settings->audio.vadThreshold = audio["vadThreshold"] | _settings->audio.vadThreshold;
            _settings->audio.sleepTimeout = audio["sleepTimeout"] | _settings->audio.sleepTimeout;
            _settings->audio.microphoneEnabled = audio["microphoneEnabled"] | _settings->audio.microphoneEnabled;
            _settings->audio.speakerEnabled = audio["speakerEnabled"] | _settings->audio.speakerEnabled;
            _settings->audio.voiceResponseEnabled = audio["voiceResponseEnabled"] | _settings->audio.voiceResponseEnabled;
            _settings->audio.wakeWordEnabled = audio["wakeWordEnabled"] | _settings->audio.wakeWordEnabled;
        }

        JsonObjectConst wifi = doc["wifi"];

        if (!wifi.isNull()) {

            _settings->wifi.ssid = wifi["ssid"] | _settings->wifi.ssid;

            // Empty/absent password keeps the stored password (GET never
            // returns it, so clients must not be forced to resend it).
            String newPassword = wifi["password"] | "";

            if (newPassword.length() > 0) {

                _settings->wifi.password = newPassword;
            }

            _settings->wifi.enabled = wifi["enabled"] | _settings->wifi.enabled;
            _settings->wifi.autoConnect = wifi["autoConnect"] | _settings->wifi.autoConnect;
            _settings->wifi.apEnabled = wifi["apEnabled"] | _settings->wifi.apEnabled;
            _settings->wifi.useStaticIP = wifi["useStaticIP"] | _settings->wifi.useStaticIP;
            _settings->wifi.ipAddress = wifi["ipAddress"] | _settings->wifi.ipAddress;
            _settings->wifi.gateway = wifi["gateway"] | _settings->wifi.gateway;
            _settings->wifi.subnet = wifi["subnet"] | _settings->wifi.subnet;
            _settings->wifi.dns1 = wifi["dns1"] | _settings->wifi.dns1;
            _settings->wifi.dns2 = wifi["dns2"] | _settings->wifi.dns2;
        }

        _settings->debugMode = doc["debugMode"] | _settings->debugMode;
        _settings->enableAuthentication =
            doc["enableAuthentication"] | _settings->enableAuthentication;

        if (!_storage->saveSettings(*_settings)) {

            sendError(500, "Failed to save settings");
            return;
        }

        if (_wifi != nullptr) {

            _wifi->updateSettings(_settings->wifi);
        }

        if (_audio != nullptr) {

            _audio->setVolume(_settings->audio.volume);
        }

        DynamicJsonDocument response(256);

        response["success"] = true;
        response["message"] = "Settings updated";

        sendJson(200, response);
    }

    // --------------------------------------------------------
    // Chat API
    // --------------------------------------------------------

    void handleChat() {

        if (!requireAuth()) return;
        

        if (!_server.hasArg("plain")) {
            sendError(400, "Missing request body");
            return;
        }

        DynamicJsonDocument request(4096);

        DeserializationError error =
            deserializeJson(request, _server.arg("plain"));

        if (error) {
            sendError(400, "Invalid JSON");
            return;
        }

        String message = request["message"] | "";

        message.trim();

        if (message.length() == 0) {
            sendError(400, "Message cannot be empty");
            return;
        }

        if (message.length() > 1500) {
            sendError(413, "Message too long");
            return;
        }

        if (_chat->isBusy()) {
            sendError(409, "Chat manager is busy");
            return;
        }

        ChatResult result =
            _chat->sendMessage(
                message,
                _settings->personality
            );

        DynamicJsonDocument response(8192);

        response["success"] = result.success;
        response["message"] = result.response;
        response["error"] = result.error;
        response["responseTime"] = result.responseTime;

        sendJson(
            result.success ? 200 : 502,
            response
        );
    }

    // --------------------------------------------------------
    // Chat Providers API
    // --------------------------------------------------------

    void handleProviders() {

        if (!requireAuth()) return;
        

        DynamicJsonDocument doc(8192);

        JsonArray providers = doc.createNestedArray("providers");

        std::vector<ChatProvider> list =
            _chat->getProviders();

        for (const auto& provider : list) {
            JsonObject item = providers.createNestedObject();

            item["id"] = provider.id;
            item["name"] = provider.name;
            item["type"] = provider.provider;
            item["model"] = provider.model;
            item["baseUrl"] = provider.baseUrl;
            item["enabled"] = provider.enabled;
            item["isDefault"] = provider.isDefault;
            item["supportsStreaming"] = provider.supportsStreaming;
            item["supportsTools"] = provider.supportsTools;

            // لا نرسل API Key إلى المتصفح.
            item["hasApiKey"] = provider.apiKey.length() > 0;
        }

        doc["success"] = true;

        sendJson(200, doc);
    }

    // --------------------------------------------------------
    // Live Providers API
    // --------------------------------------------------------

    void handleLiveProviders() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        JsonArray providers = doc.createNestedArray("providers");

        std::vector<LiveProvider> list = _liveAi->getProviders();

        for (const auto& provider : list) {

            JsonObject item = providers.createNestedObject();

            item["id"] = provider.id;
            item["name"] = provider.name;
            item["type"] = provider.provider;
            item["model"] = provider.model;
            item["baseUrl"] = provider.baseUrl;
            item["enabled"] = provider.enabled;
            item["isDefault"] = provider.isDefault;
            item["supportsRealtime"] = provider.supportsRealtime;
            item["supportsAudioInput"] = provider.supportsAudioInput;
            item["supportsAudioOutput"] = provider.supportsAudioOutput;

            // لا نرسل API Key إلى المتصفح.
            item["hasApiKey"] = provider.apiKey.length() > 0;
        }

        doc["success"] = true;
        doc["activeProvider"] =
            _liveAi->hasActiveProvider() ? _liveAi->getActiveProvider().id : "";
        doc["state"] = (int)_liveAi->getState();
        doc["error"] = _liveAi->getLastError();

        sendJson(200, doc);
    }

    // --------------------------------------------------------
    // Live proxy status and session API
    // --------------------------------------------------------

    void handleLiveStatus() {
        if (!requireAuth()) return;
        DynamicJsonDocument doc(512);
        doc["success"] = true;
        doc["connected"] = _liveAi->getState() == CONNECTION_CONNECTED;
        doc["state"] = (int)_liveAi->getState();
        doc["ready"] = _liveAi->isReady();
        doc["error"] = _liveAi->getLastError();
        sendJson(200, doc);
    }

    void handleLiveSession() {
        if (!requireAuth()) return;
        bool started = _liveAi->prepareConnection();
        DynamicJsonDocument doc(512);
        doc["success"] = started;
        doc["connected"] = _liveAi->getState() == CONNECTION_CONNECTED;
        doc["state"] = (int)_liveAi->getState();
        doc["error"] = _liveAi->getLastError();
        sendJson(started ? 202 : 400, doc);
    }

    // --------------------------------------------------------
    // Home Servers API
    // --------------------------------------------------------

    void handleServers() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        JsonArray servers = doc.createNestedArray("servers");

        std::vector<HomeServer> list = _home->getServers();

        for (const auto& server : list) {

            JsonObject item = servers.createNestedObject();

            item["id"] = server.id;
            item["name"] = server.name;
            item["type"] = server.type;
            item["baseUrl"] = server.baseUrl;
            item["enabled"] = server.enabled;
            item["isDefault"] = server.isDefault;

            // لا نرسل API Key أو كلمة المرور إلى المتصفح.
            item["hasApiKey"] = server.apiKey.length() > 0;
        }

        doc["success"] = true;
        doc["activeServer"] =
            _home->hasActiveServer() ? _home->getActiveServer().id : "";
        doc["error"] = _home->getLastError();

        sendJson(200, doc);
    }

    // --------------------------------------------------------
    // Home Assistant Action API
    // --------------------------------------------------------

    void handleHomeAction() {

        if (!requireAuth()) return;
        

        DynamicJsonDocument request(1024);

        DeserializationError error =
            deserializeJson(request, _server.arg("plain"));

        if (error) {
            sendError(400, "Invalid JSON");
            return;
        }

        String domain = request["domain"] | "";
        String service = request["service"] | "";
        String entityId = request["entity_id"] | "";

        if (domain.length() == 0 ||
            service.length() == 0 ||
            entityId.length() == 0) {

            sendError(400, "Missing action parameters");
            return;
        }

        // منع المحارف غير المسموح بها في أسماء الخدمات.
        auto validIdentifier = [](const String& value) {
            if (value.length() == 0 || value.length() > 64) {
                return false;
            }

            for (size_t i = 0; i < value.length(); i++) {
                char c = value[i];

                bool valid =
                    (c >= 'a' && c <= 'z') ||
                    (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') ||
                    c == '_' ||
                    c == '-' ||
                    c == '.';

                if (!valid) return false;
            }

            return true;
        };

        if (!validIdentifier(domain) ||
            !validIdentifier(service) ||
            !validIdentifier(entityId)) {

            sendError(400, "Invalid action identifier");
            return;
        }

        HomeActionResult result =
            _home->executeAction(
                domain,
                service,
                entityId
            );

        DynamicJsonDocument response(512);

        response["success"] = result.success;
        response["message"] = result.message;
        response["error"] = result.error;

        sendJson(
            result.success ? 200 : 502,
            response
        );
    }

    // --------------------------------------------------------
    // WiFi API
    // --------------------------------------------------------

    void handleWifiStatus() {

        if (!requireAuth()) return;
        

        DynamicJsonDocument doc(512);

        doc["success"] = true;
        doc["connected"] = _wifi->isConnected();
        doc["ssid"] = _wifi->getSSID();
        doc["ip"] = _wifi->getLocalIP();
        doc["apIP"] = _wifi->getAccessPointIP();
        doc["routerIP"] = _wifi->getRouterIP();
        doc["rssi"] = _wifi->getRSSI();
        doc["internet"] = _wifi->isInternetConnected();

        sendJson(200, doc);
    }

    void handleWifiRetry() {
        if (!requireAuth()) return;
        bool started = _wifi != nullptr && _wifi->retryNow();
        DynamicJsonDocument doc(256);
        doc["success"] = started;
        doc["message"] = started ? "Connection attempt started; check status shortly" : "No saved Wi-Fi credentials enabled";
        sendJson(started ? 202 : 400, doc);
    }

    // --------------------------------------------------------
    // Reboot API
    // --------------------------------------------------------

    void handleReboot() {

        if (!requireAuth()) return;
        

        DynamicJsonDocument doc(256);

        doc["success"] = true;
        doc["message"] = "Device restarting";

        sendJson(200, doc);

        delay(300);
        ESP.restart();
    }



    // --------------------------------------------------------
    // Login validates credentials (when enabled), then issues an HttpOnly session cookie.
    // --------------------------------------------------------

    void handleLogin() {

        Serial.println("[AUTH] POST /api/login received");
        Serial.print("[AUTH] Content length: ");
        Serial.println(_server.arg("plain").length());

        DynamicJsonDocument doc(512);

        DeserializationError parseError = deserializeJson(doc, _server.arg("plain"));
        if (parseError) {
            Serial.print("[AUTH] JSON parse failed: ");
            Serial.println(parseError.c_str());
            sendError(400, "Invalid JSON");
            return;
        }

        String username = doc["username"] | "";
        String password = doc["password"] | "";
        Serial.print("[AUTH] Username received: ");
        Serial.println(username);
        Serial.print("[AUTH] Password length received: ");
        Serial.println(password.length());

        bool credentialsRequired = _settings == nullptr || _settings->enableAuthentication;
        Serial.print("[AUTH] Authentication required: ");
        Serial.println(credentialsRequired ? "yes" : "no");
        if (credentialsRequired && !checkCredentials(username, password)) {
            Serial.println("[AUTH] FAILED: invalid username or password (HTTP 401)");
            sendError(401, "Invalid username or password");
            return;
        }

        String token = createSessionToken();
        DynamicJsonDocument response(256);
        response["success"] = true;
        response["username"] = String(WEB_USERNAME);
        _server.sendHeader("Set-Cookie", "TOKML_SESSION=" + token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=28800");
        Serial.println("[AUTH] SUCCESS: session created and Set-Cookie queued (HTTP 200)");
        sendJson(200, response);
    }

    // --------------------------------------------------------
    // Sensors API (used by the home screen presence tile)
    // --------------------------------------------------------

    void handleSensors() {

        if (!requireAuth()) return;

        SensorData data = (_sensor != nullptr) ? _sensor->getData() : *_sensorData;

        DynamicJsonDocument doc(512);

        doc["success"] = true;
        doc["radarConnected"] = data.radarConnected;
        doc["presenceDetected"] = data.presenceDetected;
        doc["movingTarget"] = data.movingTarget;
        doc["stationaryTarget"] = data.stationaryTarget;
        doc["movingDistance"] = data.movingDistance;
        doc["stationaryDistance"] = data.stationaryDistance;
        doc["movingEnergy"] = data.movingEnergy;
        doc["stationaryEnergy"] = data.stationaryEnergy;
        doc["touchDetected"] = data.touchDetected;

        sendJson(200, doc);
    }

    // --------------------------------------------------------
    // Provider upsert / delete / select helpers
    // --------------------------------------------------------

    ChatProvider parseChatProvider(JsonObjectConst obj, const String& fallbackId) {

        ChatProvider p;

        String id = obj["id"] | "";

        p.id = id.length() > 0 ? id : fallbackId;
        p.name = obj["name"] | "";
        p.provider = obj["provider"] | "custom";
        p.model = obj["model"] | "";
        p.baseUrl = obj["baseUrl"] | "";
        p.organization = obj["organization"] | "";
        p.enabled = obj["enabled"] | false;
        p.isDefault = obj["isDefault"] | false;
        p.supportsStreaming = obj["supportsStreaming"] | false;
        p.supportsTools = obj["supportsTools"] | false;
        p.timeout = obj["timeout"] | 30000;
        p.priority = obj["priority"] | 0;

        String key = obj["apiKey"] | "";

        if (key.length() > 0) {

            p.apiKey = key;

        } else {

            // Keep the stored key when editing without resending it.
            for (const auto& existing : _chat->getProviders()) {

                if (existing.id == p.id) {

                    p.apiKey = existing.apiKey;
                    break;
                }
            }
        }

        return p;
    }

    LiveProvider parseLiveProvider(JsonObjectConst obj, const String& fallbackId) {

        LiveProvider p;

        String id = obj["id"] | "";

        p.id = id.length() > 0 ? id : fallbackId;
        p.name = obj["name"] | "";
        p.provider = obj["provider"] | "gemini";
        p.model = obj["model"] | "";
        p.baseUrl = obj["baseUrl"] | "";
        p.enabled = obj["enabled"] | false;
        p.isDefault = obj["isDefault"] | false;
        p.supportsAudioInput = obj["supportsAudioInput"] | false;
        p.supportsAudioOutput = obj["supportsAudioOutput"] | false;
        p.supportsRealtime = obj["supportsRealtime"] | false;
        p.priority = obj["priority"] | 0;
        p.timeout = obj["timeout"] | 30000;

        String key = obj["apiKey"] | "";

        if (key.length() > 0) {

            p.apiKey = key;

        } else {

            for (const auto& existing : _liveAi->getProviders()) {

                if (existing.id == p.id) {

                    p.apiKey = existing.apiKey;
                    break;
                }
            }
        }

        return p;
    }

    HomeServer parseHomeServer(JsonObjectConst obj, const String& fallbackId) {

        HomeServer s;

        String id = obj["id"] | "";

        s.id = id.length() > 0 ? id : fallbackId;
        s.name = obj["name"] | "Home Assistant";
        s.type = obj["type"] | "homeassistant";
        s.baseUrl = obj["baseUrl"] | "";
        s.username = obj["username"] | "";
        s.enabled = obj["enabled"] | false;
        s.isDefault = obj["isDefault"] | false;
        s.useSSL = obj["useSSL"] | false;
        s.port = obj["port"] | 8123;

        String key = obj["apiKey"] | "";

        if (key.length() > 0) {

            s.apiKey = key;

        } else {

            for (const auto& existing : _home->getServers()) {

                if (existing.id == s.id) {

                    s.apiKey = existing.apiKey;
                    s.password = existing.password;
                    break;
                }
            }
        }

        String pass = obj["password"] | "";

        if (pass.length() > 0) s.password = pass;

        return s;
    }

    bool persistProviders() {

        if (_storage == nullptr) return false;

        bool ok = _storage->saveChatProviders(_chat->getProviders());
        ok = _storage->saveLiveProviders(_liveAi->getProviders()) && ok;
        ok = _storage->saveServers(_home->getServers()) && ok;

        return ok;
    }

    void handleUpsertProvider() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        if (deserializeJson(doc, _server.arg("plain"))) {

            sendError(400, "Invalid JSON");
            return;
        }

        ChatProvider p = parseChatProvider(doc.as<JsonObjectConst>(),
                                           "prov-" + String(millis()));

        if (p.name.length() == 0 || p.model.length() == 0 || p.baseUrl.length() == 0) {

            sendError(400, "name, model and baseUrl are required");
            return;
        }

        // Edit the complete copy, then replace the manager list once.  The
        // previous code iterated over a temporary returned by getProviders()
        // while removing and re-adding items to the manager, which was easy
        // to invalidate and could leave multiple defaults after an edit.
        auto providers = _chat->getProviders();

        bool replaced = false;

        for (auto& item : providers) {

            if (item.id == p.id) {

                item = p;
                replaced = true;
                break;
            }
        }

        if (!replaced) {

            if (providers.size() >= MAX_CHAT_PROVIDERS) {

                sendError(409, "Maximum providers reached");
                return;
            }

            providers.push_back(p);
        }

        if (p.isDefault) {

            for (auto& item : providers) {
                item.isDefault = (item.id == p.id);
            }
        }

        _chat->setProviders(providers);

        if (p.isDefault) {
            _chat->selectProvider(p.id);
        }

        if (!persistProviders()) {

            sendError(500, "Failed to save providers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        response["id"] = p.id;
        sendJson(200, response);
    }

    void handleDeleteProvider() {

        if (!requireAuth()) return;

        String id = _server.arg("id");

        if (id.length() == 0) {

            sendError(400, "Missing id");
            return;
        }

        _chat->removeProvider(id);

        if (!persistProviders()) {

            sendError(500, "Failed to save providers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        sendJson(200, response);
    }

    void handleSelectProvider() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(512);

        if (deserializeJson(doc, _server.arg("plain"))) {

            sendError(400, "Invalid JSON");
            return;
        }

        String id = doc["id"] | "";

        if (!_chat->selectProvider(id)) {

            sendError(404, "Provider not found or disabled");
            return;
        }

        auto providers = _chat->getProviders();

        for (auto& item : providers) {

            item.isDefault = (item.id == id);
        }

        _chat->setProviders(providers);
        _chat->selectProvider(id);

        if (!persistProviders()) {

            sendError(500, "Failed to save providers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        sendJson(200, response);
    }

    void handleUpsertLiveProvider() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        if (deserializeJson(doc, _server.arg("plain"))) {

            sendError(400, "Invalid JSON");
            return;
        }

        LiveProvider p = parseLiveProvider(doc.as<JsonObjectConst>(),
                                           "live-" + String(millis()));

        if (p.name.length() == 0 || p.model.length() == 0 || p.baseUrl.length() == 0) {

            sendError(400, "name, model and baseUrl are required");
            return;
        }

        auto providers = _liveAi->getProviders();

        providers.erase(
            std::remove_if(providers.begin(), providers.end(),
                           [&p](const LiveProvider& x) { return x.id == p.id; }),
            providers.end());

        if (p.isDefault) {

            for (auto& item : providers) item.isDefault = false;
        }

        providers.push_back(p);
        _liveAi->setProviders(providers);

        if (p.isDefault) _liveAi->selectProvider(p.id);

        if (!persistProviders()) {

            sendError(500, "Failed to save providers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        response["id"] = p.id;
        sendJson(200, response);
    }

    void handleDeleteLiveProvider() {

        if (!requireAuth()) return;

        String id = _server.arg("id");

        if (id.length() == 0) {

            sendError(400, "Missing id");
            return;
        }

        auto providers = _liveAi->getProviders();

        providers.erase(
            std::remove_if(providers.begin(), providers.end(),
                           [&id](const LiveProvider& x) { return x.id == id; }),
            providers.end());

        _liveAi->setProviders(providers);

        if (!persistProviders()) {

            sendError(500, "Failed to save providers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        sendJson(200, response);
    }

    void handleUpsertServer() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(4096);

        if (deserializeJson(doc, _server.arg("plain"))) {

            sendError(400, "Invalid JSON");
            return;
        }

        HomeServer s = parseHomeServer(doc.as<JsonObjectConst>(),
                                       "srv-" + String(millis()));

        if (s.baseUrl.length() == 0) {

            sendError(400, "baseUrl is required");
            return;
        }

        auto servers = _home->getServers();

        servers.erase(
            std::remove_if(servers.begin(), servers.end(),
                           [&s](const HomeServer& x) { return x.id == s.id; }),
            servers.end());

        if (s.isDefault) {

            for (auto& item : servers) item.isDefault = false;
        }

        servers.push_back(s);
        _home->setServers(servers);

        if (s.isDefault) _home->selectServer(s.id);

        if (!persistProviders()) {

            sendError(500, "Failed to save servers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        response["id"] = s.id;
        sendJson(200, response);
    }

    void handleDeleteServer() {

        if (!requireAuth()) return;

        String id = _server.arg("id");

        if (id.length() == 0) {

            sendError(400, "Missing id");
            return;
        }

        auto servers = _home->getServers();

        servers.erase(
            std::remove_if(servers.begin(), servers.end(),
                           [&id](const HomeServer& x) { return x.id == id; }),
            servers.end());

        _home->setServers(servers);

        if (!persistProviders()) {

            sendError(500, "Failed to save servers");
            return;
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        sendJson(200, response);
    }

    void handleCheckServer() {

        if (!requireAuth()) return;

        DynamicJsonDocument response(256);

        if (!_home->hasActiveServer()) {

            response["success"] = false;
            response["error"] = "No active home server configured";
            sendJson(200, response);
            return;
        }

        bool ok = _home->checkConnection();

        response["success"] = ok;
        response["error"] = ok ? "" : _home->getLastError();

        sendJson(200, response);
    }

    void handleUpdateWifi() {

        if (!requireAuth()) return;

        DynamicJsonDocument doc(2048);

        if (deserializeJson(doc, _server.arg("plain"))) {

            sendError(400, "Invalid JSON");
            return;
        }

        if (_settings == nullptr || _storage == nullptr || _wifi == nullptr) {

            sendError(500, "Server not initialized");
            return;
        }

        _settings->wifi.ssid = doc["ssid"] | _settings->wifi.ssid;

        String pass = doc["password"] | "";

        if (pass.length() > 0) _settings->wifi.password = pass;

        _settings->wifi.enabled = doc["enabled"] | _settings->wifi.enabled;
        _settings->wifi.autoConnect = doc["autoConnect"] | _settings->wifi.autoConnect;
        _settings->wifi.useStaticIP = doc["useStaticIP"] | _settings->wifi.useStaticIP;
        _settings->wifi.ipAddress = doc["ipAddress"] | _settings->wifi.ipAddress;
        _settings->wifi.gateway = doc["gateway"] | _settings->wifi.gateway;
        _settings->wifi.subnet = doc["subnet"] | _settings->wifi.subnet;
        _settings->wifi.dns1 = doc["dns1"] | _settings->wifi.dns1;
        _settings->wifi.dns2 = doc["dns2"] | _settings->wifi.dns2;

        if (!_storage->saveSettings(*_settings)) {

            sendError(500, "Failed to save WiFi settings");
            return;
        }

        _wifi->updateSettings(_settings->wifi);

        DynamicJsonDocument response(256);
        response["success"] = true;
        response["message"] = "WiFi settings saved";
        sendJson(200, response);
    }

    void handleFactoryReset() {

        if (!requireAuth()) return;

        if (_storage != nullptr) {

            _storage->saveChatProviders({});
            _storage->saveLiveProviders({});
            _storage->saveServers({});
            _storage->saveWakeWords({});

            DeviceSettings fresh;

            fresh.wifi.apSSID = _settings != nullptr ? _settings->wifi.apSSID : WIFI_AP_SSID;
            fresh.wifi.apPassword = _settings != nullptr ? _settings->wifi.apPassword : WIFI_AP_PASSWORD;

            _storage->saveSettings(fresh);
        }

        DynamicJsonDocument response(256);
        response["success"] = true;
        response["message"] = "Factory reset done - restarting";
        sendJson(200, response);

        delay(300);
        ESP.restart();
    }

    // --------------------------------------------------------
    // REST Routes
    // --------------------------------------------------------

    void setupRoutes() {

        _server.on("/", HTTP_GET, [this]() {
            handleRoot();
        });

        _server.on("/api/health", HTTP_GET, [this]() {
            handleHealth();
        });

        _server.on("/api/system", HTTP_GET, [this]() {
            handleSystem();
        });

        _server.on("/api/settings", HTTP_GET, [this]() {
            handleGetSettings();
        });

        _server.on("/api/settings", HTTP_PUT, [this]() {
            handleUpdateSettings();
        });

        _server.on("/api/chat", HTTP_POST, [this]() {
            handleChat();
        });

        _server.on("/api/providers", HTTP_GET, [this]() {
            handleProviders();
        });

        _server.on("/api/live-providers", HTTP_GET, [this]() {
            handleLiveProviders();
        });

        _server.on("/api/live/status", HTTP_GET, [this]() {
            handleLiveStatus();
        });

        _server.on("/api/live/session", HTTP_POST, [this]() {
            handleLiveSession();
        });

        _server.on("/api/servers", HTTP_GET, [this]() {
            handleServers();
        });

        _server.on("/api/home/action", HTTP_POST, [this]() {
            handleHomeAction();
        });

        _server.on("/api/wifi", HTTP_GET, [this]() {
            handleWifiStatus();
        });

        _server.on("/api/wifi/retry", HTTP_POST, [this]() {
            handleWifiRetry();
        });

        _server.on("/api/reboot", HTTP_POST, [this]() {
            handleReboot();
        });

        _server.on("/api/sensors", HTTP_GET, [this]() {
            handleSensors();
        });

        _server.on("/api/login", HTTP_POST, [this]() {
            handleLogin();
        });

        _server.on("/api/providers", HTTP_POST, [this]() {
            handleUpsertProvider();
        });

        _server.on("/api/providers", HTTP_DELETE, [this]() {
            handleDeleteProvider();
        });

        _server.on("/api/providers/select", HTTP_POST, [this]() {
            handleSelectProvider();
        });

        _server.on("/api/live-providers", HTTP_POST, [this]() {
            handleUpsertLiveProvider();
        });

        _server.on("/api/live-providers", HTTP_DELETE, [this]() {
            handleDeleteLiveProvider();
        });

        _server.on("/api/servers", HTTP_POST, [this]() {
            handleUpsertServer();
        });

        _server.on("/api/servers", HTTP_DELETE, [this]() {
            handleDeleteServer();
        });

        _server.on("/api/servers/check", HTTP_POST, [this]() {
            handleCheckServer();
        });

        _server.on("/api/wifi", HTTP_POST, [this]() {
            handleUpdateWifi();
        });

        _server.on("/api/factory-reset", HTTP_POST, [this]() {
            handleFactoryReset();
        });

        _server.onNotFound([this]() {
            sendError(404, "Endpoint not found");
        });

        _server.on(
            "/api/health",
            HTTP_OPTIONS,
            [this]() {
                handleOptions();
            }
        );

        _server.on(
            "/api/chat",
            HTTP_OPTIONS,
            [this]() {
                handleOptions();
            }
        );

        _server.on("/api/system", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/settings", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/providers", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/live-providers", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/live/status", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/live/session", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/servers", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/home/action", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/wifi", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/wifi/retry", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/reboot", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/sensors", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/login", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/providers/select", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/servers/check", HTTP_OPTIONS, [this]() { handleOptions(); });
        _server.on("/api/factory-reset", HTTP_OPTIONS, [this]() { handleOptions(); });
    }

public:

    // --------------------------------------------------------
    // Constructor
    // --------------------------------------------------------

    WebServerMgr() {
    }

    // --------------------------------------------------------
    // Begin
    // --------------------------------------------------------

    bool begin(
        StorageManager& storage,
        WifiManager& wifi,
        DisplayManager& display,
        AudioManager& audio,
        SensorManager& sensor,
        LiveAiManager& liveAi,
        ChatManager& chat,
        HomeManager& home,
        DeviceSettings& settings,
        SystemStatus& systemStatus,
        SensorData& sensorData
    ) {

        _storage = &storage;
        _wifi = &wifi;
        _display = &display;
        _audio = &audio;
        _sensor = &sensor;
        _liveAi = &liveAi;
        _chat = &chat;
        _home = &home;

        _settings = &settings;
        _systemStatus = &systemStatus;
        _sensorData = &sensorData;

        // استقبال هيدر Authorization (دخول باسم المستخدم وكلمة المرور).

        _server.collectHeaders(
            headerKeys,
            1
        );

        setupRoutes();

        _server.begin();

        _ws.begin();

        _activeInstance = this;
        _ws.onEvent(WebServerMgr::webSocketEventThunk);

        _started = true;

        Serial.println();
        Serial.println("================================");
        Serial.println(" TOKML AI SMART WEB SERVER");
        Serial.println("================================");
        Serial.print("HTTP Port: ");
        Serial.println(HTTP_PORT);
        Serial.print("WebSocket Port: ");
        Serial.println(WEBSOCKET_PORT);
        Serial.print("Web Interface: http://");
        Serial.println(_wifi->getLocalIP());
        Serial.println("Login: username + password (no API token)");
        Serial.println("================================");

        return true;
    }

    // --------------------------------------------------------
    // Loop
    // --------------------------------------------------------

    void loop() {

        if (!_started) {
            return;
        }

        _server.handleClient();
        // Sleep is a display/robot idle state only; keep Wi-Fi, HTTP and WS
        // services running. An active browser connection counts as activity.
        if (_server.client().connected()) {
            _lastActivity = millis();
            lastTouchActivity = millis();
        }

        _ws.loop();
        for (uint8_t i = 0; i < WS_AUTH_SLOTS; ++i) {
            if (_wsAuthenticated[i] && _ws.clientIsConnected(i)) {
                lastTouchActivity = millis();
                break;
            }
        }

        unsigned long now = millis();

        if (now - _lastBroadcast >= BROADCAST_INTERVAL) {
            _lastBroadcast = now;

            broadcastStatus();
        }
    }

    // --------------------------------------------------------
    // Broadcast System Status
    // --------------------------------------------------------

    void broadcastStatus() {

        DynamicJsonDocument doc(512);

        doc["type"] = "status";
        doc["uptime"] = millis() / 1000;
        doc["freeHeap"] = ESP.getFreeHeap();

        doc["wifi"] = _wifi->isConnected();

        doc["recording"] = _audio->isRecording();
        doc["playing"] = _audio->isPlaying();

        doc["presence"] = _sensorData->presenceDetected;
        doc["radarConnected"] = _sensorData->radarConnected;

        String output;

        serializeJson(doc, output);

        // Send only to authenticated clients (broadcastTXT would also
        // reach unauthenticated sockets).
        for (uint8_t i = 0; i < WS_AUTH_SLOTS; i++) {

            if (_wsAuthenticated[i] && _ws.clientIsConnected(i)) {

                _ws.sendTXT(i, output);
            }
        }
    }

    // --------------------------------------------------------
    // Accessors
    // --------------------------------------------------------

    bool isRunning() const {
        return _started;
    }

    // Kept for source compatibility: there is no API token anymore,
    // login is by username/password only.
    String getAuthToken() const {
        return "";
    }

    void stop() {
        if (!_started) return;

        _server.stop();
        _ws.disconnect();
        _started = false;

        if (_activeInstance == this) {
            _activeInstance = nullptr;
        }
    }
};

WebServerMgr* WebServerMgr::_activeInstance = nullptr;


// ============================================================
// Embedded Web Interface
// ============================================================

const char WebServerMgr::INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ar" dir="rtl">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#02040f">
<title>TOKML AI SMART</title>
<style>
:root{
  --cyan:#22d3ee; --blue:#3b82f6; --purple:#a855f7; --pink:#ec4899;
  --bg:#02040f; --card:#071026; --card2:#0a1730; --muted:#8ea3c8; --text:#eaf6ff;
  --green:#34d399; --red:#fb7185;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;padding:0;background:radial-gradient(900px 600px at 50% -10%,#102a5e 0%,var(--bg) 55%);color:var(--text);font-family:"Segoe UI",Tahoma,Arial,sans-serif;min-height:100%}
body{padding:14px 10px 30px}
.phone{max-width:430px;margin:0 auto;border:2px solid var(--cyan);border-radius:30px;padding:14px 14px 18px;background:linear-gradient(180deg,#050b1e,#02040f);box-shadow:0 0 22px rgba(34,211,238,.55),0 0 60px rgba(168,85,247,.25),inset 0 0 30px rgba(59,130,246,.12);position:relative;overflow:hidden}
.phone:before{content:"";position:absolute;inset:0;border-radius:28px;pointer-events:none;box-shadow:inset 0 0 0 1px rgba(236,72,153,.35)}
.topbar{display:flex;align-items:center;gap:10px;border:1px solid rgba(34,211,238,.6);border-radius:18px;padding:8px 10px;background:rgba(10,23,48,.7)}
.backbtn{width:34px;height:34px;min-width:34px;border-radius:50%;border:1px solid var(--cyan);background:#0a1730;color:var(--cyan);font-size:17px;cursor:pointer;box-shadow:0 0 10px rgba(34,211,238,.5)}
.brand{flex:1;text-align:center;line-height:1.15}
.brand .t{font-weight:800;font-size:17px;letter-spacing:.5px;background:linear-gradient(90deg,var(--cyan),var(--pink));-webkit-background-clip:text;background-clip:text;color:transparent}
.brand .s{font-size:10px;color:var(--muted);letter-spacing:2px}
.pill{font-size:11px;border:1px solid rgba(168,85,247,.7);color:#e9d5ff;border-radius:999px;padding:4px 8px;background:rgba(88,28,135,.35);white-space:nowrap}
.pill b{color:var(--cyan)}
.screen{display:none;padding-top:14px}
.screen.active{display:block;animation:fade .25s ease}
@keyframes fade{from{opacity:0;transform:translateY(6px)}to{opacity:1;transform:none}}
h2{margin:2px 0 4px;font-size:21px;text-align:center;text-shadow:0 0 12px rgba(34,211,238,.6)}
.sub{text-align:center;color:var(--muted);font-size:12.5px;margin:0 0 14px}
.card{border:1.5px solid rgba(34,211,238,.65);border-radius:20px;background:linear-gradient(180deg,var(--card2),var(--card));padding:14px;margin-bottom:12px;box-shadow:0 0 14px rgba(34,211,238,.22),inset 0 0 18px rgba(59,130,246,.08)}
label{display:block;font-size:13px;color:#bfe9ff;margin:10px 0 5px;font-weight:600}
input,select,textarea{width:100%;background:#050b1e;border:1.5px solid rgba(34,211,238,.55);color:var(--text);border-radius:12px;padding:11px 12px;font-size:14px;outline:none;font-family:inherit}
input:focus,select:focus,textarea:focus{border-color:var(--pink);box-shadow:0 0 10px rgba(236,72,153,.45)}
textarea{resize:vertical;min-height:70px}
.btn{border:none;cursor:pointer;border-radius:14px;padding:12px 18px;font-size:15px;font-weight:700;color:#fff;background:linear-gradient(90deg,var(--blue),var(--purple),var(--pink));box-shadow:0 0 14px rgba(168,85,247,.55);font-family:inherit}
.btn:active{transform:scale(.98)}
.btn.full{width:100%}
.btn.ghost{background:#0a1730;border:1.5px solid var(--cyan);color:var(--cyan);box-shadow:0 0 10px rgba(34,211,238,.35)}
.btn.danger{background:linear-gradient(90deg,#e11d48,#9333ea)}
.btn.small{padding:7px 12px;font-size:12.5px;border-radius:10px}
.row{display:flex;gap:10px}.row>*{flex:1}
.hidden{display:none!important}
.muted{color:var(--muted);font-size:12.5px;line-height:1.7}
.msg{min-height:20px;font-size:13px;margin-top:10px;text-align:center}
.msg.ok{color:var(--green)}.msg.err{color:var(--red)}
/* robot */
.ready{display:flex;align-items:center;justify-content:center;gap:8px;font-size:16px;font-weight:700;margin:6px 0 12px}
.dot{width:13px;height:13px;border-radius:50%;background:var(--green);box-shadow:0 0 12px var(--green),0 0 22px var(--green);animation:pulse 1.6s infinite}
@keyframes pulse{0%,100%{transform:scale(1);opacity:1}50%{transform:scale(1.25);opacity:.7}}
.robot{width:250px;height:225px;margin:4px auto 6px;border:3px solid var(--cyan);border-radius:44px;position:relative;background:radial-gradient(200px 160px at 50% 35%,#0b2350,#03061a 75%);box-shadow:0 0 24px rgba(34,211,238,.7),inset 0 0 34px rgba(59,130,246,.35)}
.robot .ant{position:absolute;top:-22px;width:14px;height:14px;border-radius:50%;background:var(--cyan);box-shadow:0 0 12px var(--cyan)}
.robot .ant.a1{right:52px}.robot .ant.a2{left:52px}
.robot .ant:before{content:"";position:absolute;top:12px;left:6px;width:2px;height:14px;background:var(--cyan);box-shadow:0 0 8px var(--cyan)}
.eyes{display:flex;justify-content:space-between;padding:64px 42px 0}
.eye{width:62px;height:62px;border-radius:50%;border:4px solid var(--cyan);box-shadow:0 0 16px var(--cyan),inset 0 0 14px rgba(34,211,238,.6);background:radial-gradient(circle at 38% 32%,#bff3ff 0 9px,#2563eb 26px,#020617 62px);animation:blink 4.5s infinite;transform-origin:center}
@keyframes blink{0%,92%,100%{transform:scaleY(1)}95%{transform:scaleY(.08)}}
.mouth{width:74px;height:34px;margin:16px auto 0;border-bottom:6px solid var(--pink);border-radius:0 0 60px 60px;box-shadow:0 8px 14px -6px var(--pink);filter:drop-shadow(0 0 8px var(--pink))}
.robot.speaking .mouth{animation:talk .35s infinite alternate}
@keyframes talk{from{transform:scaleY(.5)}to{transform:scaleY(1.25)}}
.robot.sleeping .eye{animation:none;transform:scaleY(.12)}
.devname{text-align:center;font-size:22px;font-weight:800;letter-spacing:1px;color:var(--cyan);text-shadow:0 0 14px rgba(34,211,238,.8);margin-top:8px}
.devsub{text-align:center;color:#dbeafe;font-size:14px;margin-bottom:12px}
.voicebar{display:flex;align-items:center;gap:10px;border:1.5px solid rgba(168,85,247,.7);border-radius:20px;padding:10px;background:rgba(10,23,48,.75);box-shadow:0 0 14px rgba(168,85,247,.3)}
.micbtn{width:66px;height:66px;min-width:66px;border-radius:50%;border:3px solid var(--cyan);background:radial-gradient(circle at 35% 30%,#1d4ed8,#050b1e 70%);color:#fff;font-size:24px;cursor:pointer;box-shadow:0 0 18px rgba(34,211,238,.8)}
.micbtn.on{animation:pulse 1s infinite;border-color:var(--pink);box-shadow:0 0 24px var(--pink)}
.sidebtn{width:46px;height:46px;min-width:46px;border-radius:14px;border:1.5px solid var(--purple);background:#150826;color:#e9d5ff;font-size:17px;cursor:pointer}
.wave{flex:1;display:flex;align-items:center;justify-content:center;gap:3px;height:30px}
.wave span{width:4px;border-radius:4px;background:linear-gradient(180deg,var(--pink),var(--purple));box-shadow:0 0 8px var(--pink);height:8px}
.wave.live span{animation:wv .7s infinite alternate}
.wave.live span:nth-child(2){animation-delay:.15s}.wave.live span:nth-child(3){animation-delay:.3s}.wave.live span:nth-child(4){animation-delay:.45s}.wave.live span:nth-child(5){animation-delay:.6s}
@keyframes wv{from{height:6px}to{height:26px}}
.chatrow{display:flex;gap:8px;margin-top:10px}
.chatrow input{flex:1}
.log{max-height:230px;overflow:auto;border:1.5px solid rgba(34,211,238,.45);border-radius:16px;padding:10px;background:#03061a;margin-top:10px;font-size:13.5px;line-height:1.8}
.log .u{color:#7dd3fc}.log .a{color:#f9a8d4}.log .sys{color:var(--muted);font-size:12px}
/* menu list */
.menuitem{display:flex;align-items:center;gap:12px;width:100%;text-align:right;border:1.5px solid rgba(34,211,238,.6);border-radius:18px;background:linear-gradient(90deg,rgba(10,23,48,.9),rgba(21,8,38,.9));color:var(--text);padding:13px 14px;margin-bottom:10px;cursor:pointer;font-family:inherit;box-shadow:0 0 10px rgba(34,211,238,.18)}
.menuitem:active{transform:scale(.99)}
.menuitem .ic{width:44px;height:44px;min-width:44px;border-radius:12px;display:grid;place-items:center;font-size:21px;border:1.5px solid var(--cyan);color:var(--cyan);background:#050b1e;box-shadow:0 0 10px rgba(34,211,238,.4)}
.menuitem .tt{flex:1}
.menuitem .tt b{display:block;font-size:15.5px}
.menuitem .tt small{color:var(--muted);font-size:11.5px}
.menuitem .arr{color:var(--cyan);font-size:19px}
.tabs{display:flex;gap:8px;margin-bottom:12px}
.tabs button{flex:1;padding:9px;border-radius:12px;border:1.5px solid rgba(34,211,238,.5);background:#050b1e;color:var(--muted);cursor:pointer;font-family:inherit;font-weight:700;font-size:13px}
.tabs button.on{background:linear-gradient(90deg,var(--blue),var(--purple));color:#fff;box-shadow:0 0 12px rgba(168,85,247,.6)}
.itemrow{display:flex;align-items:center;gap:10px;border:1.5px solid rgba(34,211,238,.5);border-radius:16px;padding:11px 12px;margin-bottom:9px;background:#050b1e}
.itemrow .ic{width:40px;height:40px;min-width:40px;border-radius:50%;display:grid;place-items:center;font-weight:800;border:2px solid var(--cyan);color:var(--cyan);background:#0a1730}
.itemrow .tt{flex:1;min-width:0}
.itemrow .tt b{display:block;font-size:14.5px}
.itemrow .tt small{color:var(--muted);font-size:11.5px;word-break:break-all}
.chk{width:24px;height:24px;min-width:24px;border-radius:50%;border:2px solid var(--green);color:var(--green);display:grid;place-items:center;font-size:13px}
.chk.off{border-color:#475569;color:#475569}
.switchrow{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:11px 2px;border-bottom:1px solid rgba(34,211,238,.18);font-size:14px}
.switchrow:last-child{border-bottom:none}
.sw{width:52px;height:28px;min-width:52px;border-radius:999px;border:2px solid var(--cyan);background:#050b1e;position:relative;cursor:pointer}
.sw:after{content:"";position:absolute;top:2px;right:3px;width:20px;height:20px;border-radius:50%;background:#64748b;transition:.2s}
.sw.on{background:rgba(52,211,153,.25);border-color:var(--green)}
.sw.on:after{right:25px;background:var(--green);box-shadow:0 0 10px var(--green)}
.sw.dis{opacity:.45;cursor:not-allowed}
input[type=range]{padding:0;border:none;background:transparent;accent-color:var(--cyan);height:26px}
.rangeval{color:var(--cyan);font-weight:700;font-size:13px;min-width:44px;text-align:left}
.seg{display:flex;gap:8px}
.seg button{flex:1;padding:10px;border-radius:12px;border:1.5px solid rgba(34,211,238,.5);background:#050b1e;color:var(--muted);cursor:pointer;font-family:inherit;font-weight:700}
.seg button.on{background:linear-gradient(90deg,var(--purple),var(--pink));color:#fff;box-shadow:0 0 12px rgba(236,72,153,.55)}
.avatars{display:flex;gap:9px;overflow-x:auto;padding:4px 2px 10px}
.av{flex:1;min-width:62px;text-align:center;cursor:pointer}
.av .face{width:58px;height:58px;margin:0 auto;border-radius:18px;border:2.5px solid var(--cyan);display:grid;place-items:center;font-size:24px;background:radial-gradient(circle at 50% 35%,#123,#03061a);box-shadow:0 0 10px rgba(34,211,238,.4)}
.av.sel .face{border-color:var(--pink);box-shadow:0 0 16px var(--pink)}
.av small{display:block;margin-top:5px;font-size:10.5px;color:var(--muted)}
.av.sel small{color:#f9a8d4}
.statgrid{display:grid;grid-template-columns:1fr 1fr;gap:9px}
.stat{border:1.5px solid rgba(34,211,238,.5);border-radius:16px;padding:11px;background:#050b1e;text-align:center}
.stat b{display:block;color:var(--cyan);font-size:16px;margin-top:3px;word-break:break-all}
.stat span{font-size:11.5px;color:var(--muted)}
details{border:1.5px solid rgba(34,211,238,.5);border-radius:16px;padding:10px 12px;margin-bottom:10px;background:#050b1e}
summary{cursor:pointer;font-weight:700;color:#bfe9ff;font-size:14px}
.footbtns{display:flex;gap:9px;margin-top:12px}
.footbtns .btn{flex:1;font-size:13px;padding:11px 6px}
pre{white-space:pre-wrap;word-break:break-word;background:#03061a;border:1px solid rgba(34,211,238,.4);border-radius:12px;padding:10px;font-size:11.5px;max-height:200px;overflow:auto;direction:ltr;text-align:left}
.notice{border:1.5px solid rgba(251,191,36,.7);background:rgba(120,53,15,.25);border-radius:14px;padding:10px 12px;font-size:12.5px;line-height:1.8;color:#fde68a;margin-bottom:12px}

/* v3.1 preview/live UI additions */
.livehero{border:1.5px solid rgba(236,72,153,.75);border-radius:22px;padding:14px;background:radial-gradient(circle at 50% 20%,rgba(168,85,247,.28),#050b1e 65%);box-shadow:0 0 18px rgba(236,72,153,.25);text-align:center}
.live-state{display:inline-flex;align-items:center;gap:8px;border:1px solid var(--cyan);border-radius:999px;padding:7px 12px;color:var(--cyan);font-weight:700;margin:8px}
.live-state .ldot{width:10px;height:10px;border-radius:50%;background:var(--green);box-shadow:0 0 10px var(--green)}
.live-actions{display:grid;grid-template-columns:1fr 1fr;gap:9px;margin-top:12px}
.voicegrid{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.voicecard{border:1.5px solid rgba(34,211,238,.5);border-radius:14px;padding:9px;background:#050b1e;cursor:pointer;text-align:right}
.voicecard.sel{border-color:var(--pink);box-shadow:0 0 14px rgba(236,72,153,.45);background:linear-gradient(90deg,#170a32,#07152d)}
.voicecard b{display:block;color:#e9d5ff}.voicecard small{color:var(--muted)}
.meter{height:13px;border-radius:999px;background:#020617;border:1px solid rgba(34,211,238,.5);overflow:hidden;margin:10px 0}.meter i{display:block;width:28%;height:100%;background:linear-gradient(90deg,var(--cyan),var(--purple),var(--pink));box-shadow:0 0 12px var(--cyan);transition:width .2s}
.roomgrid{display:grid;grid-template-columns:1fr 1fr;gap:9px}.room{border:1.5px solid rgba(34,211,238,.55);border-radius:17px;padding:12px;background:linear-gradient(180deg,#0a1730,#050b1e);cursor:pointer}.room.sel{border-color:var(--pink);box-shadow:0 0 15px rgba(236,72,153,.4)}.room b{display:block}.room small{color:var(--muted)}
.device{display:flex;align-items:center;justify-content:space-between;border:1px solid rgba(34,211,238,.35);border-radius:13px;padding:10px;margin-top:8px;background:#03061a}.device .dstate{color:var(--green);font-size:12px}.device.off .dstate{color:#64748b}
.robot.excited .eye{animation:excite .45s infinite alternate}.robot.thinking .eye{transform:translateX(7px)}.robot.happy .mouth{height:38px}.robot.waking .eye{animation:wake .8s ease}.robot.listening{box-shadow:0 0 38px rgba(34,211,238,.95),inset 0 0 34px rgba(59,130,246,.5)}
@keyframes excite{from{transform:scale(1)}to{transform:scale(1.14)}}@keyframes wake{from{transform:scaleY(.08)}to{transform:scaleY(1)}}
@media(max-width:360px){.voicegrid,.roomgrid{grid-template-columns:1fr}.live-actions{grid-template-columns:1fr}}

/* v3.2 mode-routing and real robot personality cards */
.modecards{display:grid;grid-template-columns:1fr 1fr;gap:9px}.modecard{border:1.5px solid rgba(34,211,238,.55);border-radius:16px;padding:12px;background:linear-gradient(145deg,#07162c,#0b0520);cursor:pointer}.modecard.sel{border-color:var(--pink);box-shadow:0 0 17px rgba(236,72,153,.5)}.modecard b{display:block;color:#e9d5ff}.modecard small{color:var(--muted);line-height:1.6}.home-live{display:none;border:1.5px solid var(--pink);border-radius:22px;padding:12px;background:radial-gradient(circle at 50% 10%,rgba(168,85,247,.35),#050b1e 68%);box-shadow:0 0 20px rgba(236,72,153,.25);text-align:center;margin-bottom:12px}.home-live.on{display:block}.home-live .mini-title{color:#f9a8d4;font-weight:800}.home-live .live-actions{display:grid;grid-template-columns:1fr 1fr;gap:8px}.home-live .live-state{margin:6px}.person-grid{display:grid;grid-template-columns:1fr 1fr;gap:10px}.person-card{border:1.5px solid rgba(34,211,238,.48);border-radius:18px;padding:10px;background:linear-gradient(160deg,#06172d,#10051e);cursor:pointer;text-align:center}.person-card.sel{border-color:var(--pink);box-shadow:0 0 18px rgba(236,72,153,.5)}.person-card h4{margin:7px 0 0;color:#e9d5ff}.person-card small{color:var(--muted)}.botface{height:94px;position:relative;margin:auto;width:110px;border:2px solid var(--cyan);border-radius:34px 34px 26px 26px;background:radial-gradient(circle at 50% 36%,#132e56,#040818 70%);box-shadow:0 0 14px rgba(34,211,238,.42),inset 0 0 17px rgba(139,92,246,.3)}.botface:before,.botface:after{content:"";position:absolute;top:37px;width:20px;height:12px;border-radius:50%;background:var(--eye,#67e8f9);box-shadow:0 0 12px var(--eye,#67e8f9)}.botface:before{left:23px}.botface:after{right:23px}.botmouth{position:absolute;left:35px;right:35px;bottom:19px;height:8px;border:2px solid var(--light,#a78bfa);border-top:0;border-radius:0 0 14px 14px}.botface.nova{--eye:#f9a8d4;--light:#f472b6;border-color:#f472b6}.botface.aura{--eye:#67e8f9;--light:#c4b5fd;border-color:#22d3ee}.botface.titan{--eye:#fbbf24;--light:#fb923c;border-color:#a78bfa;border-radius:22px}.botface.luna{--eye:#c4b5fd;--light:#67e8f9;border-color:#c4b5fd;border-radius:45%}.botface.luna .botmouth{height:3px}.botface.tokml{--eye:#67e8f9;--light:#22d3ee}.preview-face{margin:12px auto;width:150px;height:128px}.person-actions{display:grid;grid-template-columns:1fr 1fr;gap:9px}.colorrow{display:grid;grid-template-columns:1fr 1fr;gap:9px}.color-input{height:42px;padding:4px;cursor:pointer}.home-live .homebot{transform:scale(.72);margin:-12px auto}
@media(max-width:360px){.modecards,.person-grid{grid-template-columns:1fr}.colorrow{grid-template-columns:1fr}}

/* v3.3 unified TOKML reference face engine */
.connection-status{display:inline-flex;align-items:center;gap:8px;margin:4px auto 9px;padding:7px 16px;border:1.5px solid var(--cyan);border-radius:999px;color:#bff8ff;font-weight:800;background:rgba(3,18,42,.8);box-shadow:0 0 14px rgba(34,211,238,.5)}.connection-status:before{content:"";width:9px;height:9px;border-radius:50%;background:var(--green);box-shadow:0 0 10px var(--green)}.connection-status.live{border-color:var(--pink);color:#f9a8d4;box-shadow:0 0 15px rgba(236,72,153,.55)}.connection-status.live:before{background:var(--pink);box-shadow:0 0 10px var(--pink)}.connection-status.offline{border-color:#64748b;color:#cbd5e1;box-shadow:none}.connection-status.offline:before{background:#64748b;box-shadow:none}
.robot{border-radius:34px 34px 28px 28px;background:radial-gradient(180px 145px at 50% 34%,#123a72,#030713 72%);box-shadow:0 0 20px rgba(34,211,238,.85),0 0 48px rgba(37,99,235,.35),inset 0 0 38px rgba(59,130,246,.45)}.robot:after{content:"";position:absolute;inset:8px;border:1px solid rgba(103,232,249,.32);border-radius:27px 27px 21px 21px;pointer-events:none}.robot .eyes{position:relative;z-index:1}.robot .eye{position:relative;overflow:hidden;background:radial-gradient(circle at 38% 30%,#fff 0 8px,#a5f3fc 10px,#2563eb 28px,#020617 63px);box-shadow:0 0 19px var(--cyan),inset 0 0 14px rgba(34,211,238,.7)}.robot .eye:after{content:"";position:absolute;width:21px;height:21px;border-radius:50%;background:#020617;left:23px;top:23px;box-shadow:3px 3px 0 #0b2c70,0 0 8px #020617;animation:lookAround 5.6s ease-in-out infinite}.robot .eye:nth-child(2):after{animation-delay:-2.8s}@keyframes lookAround{0%,18%{transform:translate(0,0)}30%,44%{transform:translate(-6px,2px)}55%,72%{transform:translate(5px,-2px)}84%,100%{transform:translate(0,0)}}
.robot.thinking .eye:after{animation:thinkLook .8s ease-in-out infinite alternate}.robot.speaking .mouth{height:30px;border-bottom-width:7px}.robot.listening .eye{animation:blink 4.5s infinite,listenPulse 1.4s infinite alternate}@keyframes listenPulse{from{box-shadow:0 0 16px var(--cyan),inset 0 0 14px rgba(34,211,238,.6)}to{box-shadow:0 0 30px #67e8f9,inset 0 0 20px rgba(34,211,238,.9)}}@keyframes thinkLook{from{transform:translate(-5px,1px)}to{transform:translate(6px,-2px)}}
.robot.error{border-color:#fb7185;box-shadow:0 0 25px rgba(251,113,133,.75)}.robot.error .eye:after{background:#ef4444}.robot.waking{animation:wakeFace .8s ease}.robot.happy .mouth{border-bottom-color:#f9a8d4;filter:drop-shadow(0 0 12px #f9a8d4)}@keyframes wakeFace{from{transform:scale(.94);opacity:.55}to{transform:scale(1);opacity:1}}
</style>
</head>
<body>
<div class="phone">

  <div class="topbar">
    <button class="backbtn" id="backBtn" onclick="goBack()" title="رجوع">&#8592;</button>
    <div class="brand">
      <div class="t">TOKML AI SMART</div>
      <div class="s">Your Smart AI Assistant &#10022;</div>
    </div>
    <div class="pill" id="topPill">IP: <b>--</b></div>
  </div>

  <!-- ===== AUTH ===== -->
  <section class="screen active" id="scr-auth">
    <div class="robot" style="width:200px;height:180px">
      <div class="ant a1"></div><div class="ant a2"></div>
      <div class="eyes"><div class="eye"></div><div class="eye"></div></div>
      <div class="mouth"></div>
    </div>
    <h2>أهلاً.. أنا TOKML</h2>
    <p class="sub">خلينا نوصل بالجهاز أولاً — سجّل الدخول باسم المستخدم وكلمة المرور</p>
    <div class="card">
      <label>اسم المستخدم</label>
      <input id="userInput" type="text" placeholder="admin" autocomplete="username">
      <label>كلمة المرور</label>
      <input id="passInput" type="password" placeholder="••••••••" autocomplete="current-password" onkeydown="if(event.key==='Enter')authenticate()">
      <div style="height:12px"></div>
      <button class="btn full" onclick="authenticate()">&#128225; اتصال بالجهاز</button>
      <p class="msg" id="authMsg"></p>
      <p class="muted">الدخول باسم المستخدم وكلمة المرور فقط — بدون API Token. المصادقة تحفظ جلسة محلية آمنة ولا تستخدم API Token.</p>
    </div>
  </section>

  <!-- ===== HOME / ASSISTANT ===== -->
  <section class="screen" id="scr-home">
    <div class="ready"><span class="dot" id="readyDot"></span><span id="readyText">جاهز للاستماع</span></div>
    <div class="robot" id="robotFace">
      <div class="ant a1"></div><div class="ant a2"></div>
      <div class="eyes"><div class="eye"></div><div class="eye"></div></div>
      <div class="mouth"></div>
    </div>
    <div class="connection-status" id="connectionStatus">متصل محليًا</div>
    <div class="devname">TOKML AI</div>
    <div class="devsub">المساعد الذكي المتطور</div>

    <div class="voicebar">
      <button class="sidebtn" onclick="showScreen('scr-settings')" title="الإعدادات">&#9881;</button>
      <div class="wave" id="wave"><span></span><span></span><span></span><span></span><span></span></div>
      <button class="micbtn" id="micBtn" onclick="toggleMic()" title="ميكروفون المتصفح">&#127908;</button>
      <div class="wave" id="wave2"><span></span><span></span><span></span><span></span><span></span></div>
      <button class="sidebtn" onclick="speakLast()" title="إعادة النطق">&#128266;</button>
    </div>

    <div class="chatrow">
      <input id="chatInput" placeholder="اكتب رسالتك هنا..." onkeydown="if(event.key==='Enter')sendChat()">
      <button class="btn" onclick="sendChat()">إرسال &#10095;</button>
    </div>
    <div class="log" id="chatLog"><div class="sys">مرحباً بك في TOKML AI SMART — اكتب رسالة أو اضغط الميكروفون للتحدث (يتطلب متصفح Chrome).</div></div>

    <div class="footbtns">
      <button class="btn ghost" onclick="showScreen('scr-settings')">الإعدادات</button>
      <button class="btn ghost" onclick="showScreen('scr-wifi')">الواي فاي</button>
      <button class="btn ghost" onclick="loadHomeStatus(true)">تحديث الحالة</button>
    </div>
    <div class="statgrid" style="margin-top:12px">
      <div class="stat"><span>واي فاي</span><b id="stWifi">--</b></div>
      <div class="stat"><span>ذاكرة حرة</span><b id="stHeap">--</b></div>
      <div class="stat"><span>حضور (رادار)</span><b id="stPresence">--</b></div>
      <div class="stat"><span>مدة التشغيل</span><b id="stUptime">--</b></div>
    </div>
  </section>

  <!-- ===== SETTINGS MENU ===== -->
  <section class="screen" id="scr-settings">
    <h2>&#9881; الإعدادات</h2>
    <p class="sub">تحكم كامل في جميع إعدادات TOKML</p>
    <button class="menuitem" onclick="showScreen('scr-personality')"><span class="ic">&#129302;</span><span class="tt"><b>الشخصيات</b><small>تخصيص شخصية المساعد والأسلوب والشخصية</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-engines')"><span class="ic">AI</span><span class="tt"><b>محركات الذكاء الاصطناعي</b><small>إدارة مزودي الذكاء الاصطناعي (Gemini - Groq - DeepSeek)</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-sleep')"><span class="ic">&#128164;</span><span class="tt"><b>النوم والاستيقاظ</b><small>Sleep Timeout وWake Word وVAD</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-voices')"><span class="ic">&#128266;</span><span class="tt"><b>الأصوات</b><small>اختيار الصوت وإعدادات الصوت والاتصال بالسماعات</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-models')"><span class="ic">&#129518;</span><span class="tt"><b>النماذج</b><small>إدارة نماذج المحادثة والمفاتيح</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-tools')"><span class="ic">&#128736;</span><span class="tt"><b>الأدوات</b><small>إضافة وتفعيل الأدوات والتكاملات</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-security')"><span class="ic">&#128274;</span><span class="tt"><b>الأمان والصلاحيات</b><small>حماية حسابك وإدارة الصلاحيات</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-devices')"><span class="ic">&#127760;</span><span class="tt"><b>الأجهزة والشبكات</b><small>الواي فاي والخوادم والأجهزة الذكية</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-smart-home')"><span class="ic">&#127968;</span><span class="tt"><b>Smart Home</b><small>الغرف والأجهزة والحالات الحقيقية</small></span><span class="arr">&#10094;</span></button>
    <button class="menuitem" onclick="showScreen('scr-advanced')"><span class="ic">&#9881;</span><span class="tt"><b>الإعدادات المتقدمة</b><small>الشبكة، النظام، إعادة التعيين</small></span><span class="arr">&#10094;</span></button>
  </section>

  <!-- ===== PERSONALITY ===== -->
  <section class="screen" id="scr-personality"><h2>الشخصيات</h2><p class="sub">تخصيص شخصية المساعد</p><div class="card"><label>بيانات الشخصية — الاسم</label><input id="pName" placeholder="TOKML"><label>النوع</label><div class="seg"><button id="pGenderM" onclick="setGender('male')">رجل</button><button id="pGenderF" onclick="setGender('female')">امرأة</button></div><label>وصف اختياري للشخصية</label><textarea id="pPrompt" placeholder="مساعد ذكي وودود..."></textarea></div><div class="card"><b>معرض الشخصيات الروبوتية</b><div class="person-grid" id="avatarRow"><div class="person-card sel" data-av="TOKML" onclick="pickAvatar(this)"><div class="botface tokml"><div class="botmouth"></div></div><h4>TOKML Original</h4><small>تقني · متوازن</small></div><div class="person-card" data-av="Nova" onclick="pickAvatar(this)"><div class="botface nova"><div class="botmouth"></div></div><h4>Nova</h4><small>حيوية · سريعة</small></div><div class="person-card" data-av="Aura" onclick="pickAvatar(this)"><div class="botface aura"><div class="botmouth"></div></div><h4>Aura</h4><small>هادئة · حكيمة</small></div><div class="person-card" data-av="Titan" onclick="pickAvatar(this)"><div class="botface titan"><div class="botmouth"></div></div><h4>Titan</h4><small>قوية · عملية</small></div><div class="person-card" data-av="Luna" onclick="pickAvatar(this)"><div class="botface luna"><div class="botmouth"></div></div><h4>Luna</h4><small>لطيفة · دافئة</small></div></div><div class="preview-face botface tokml" id="personPreview"><div class="botmouth"></div></div><button class="btn ghost full" onclick="previewPersonality()">معاينة الشخصية</button></div><div class="card"><b>إعدادات التخصيص المتقدمة</b><div class="colorrow"><div><label>لون العينين</label><input id="pEyeColor" class="color-input" type="color" value="#67e8f9"></div><div><label>لون الإضاءة</label><input id="pLightColor" class="color-input" type="color" value="#a78bfa"></div></div><label>شكل الفم</label><select id="pMouth"><option value="smile">ابتسامة</option><option value="line">خط مستقيم</option><option value="talk">متحدث</option><option value="soft">ناعم</option></select><label>لغة الردود</label><select id="pLang"><option value="ar">العربية</option><option value="en">English</option></select><label>درجة الإبداع: <span class="rangeval" id="pTempVal">0.7</span></label><input type="range" id="pTemp" min="0" max="1.5" step="0.1" value="0.7" oninput="$('pTempVal').textContent=(+this.value).toFixed(1)"><div class="person-actions"><button class="btn danger" onclick="resetPersonality()">إعادة تعيين</button><button class="btn" onclick="savePersonality()">حفظ التغييرات</button></div><p class="msg" id="pMsg"></p></div></section>

  <!-- ===== ENGINES (LIVE) ===== -->
  <section class="screen" id="scr-engines"><h2>محركات الذكاء الاصطناعي</h2><p class="sub">اختر طريقة تشغيل المساعد — وتظهر المكالمة على الشاشة الرئيسية</p><div class="card"><b>طريقة التشغيل</b><div class="modecards" id="aiModeCards"><div class="modecard sel" data-mode="local" onclick="selectAIMode(this)"><b>Local AI</b><small>تشغيل المساعد المحلي والواجهة المعتادة.</small></div><div class="modecard" data-mode="gemini_live" onclick="selectAIMode(this)"><b>Gemini Live</b><small>محادثة صوتية مباشرة عبر Proxy آمن عند التفعيل.</small></div><div class="modecard" data-mode="other" onclick="selectAIMode(this)"><b>مزود آخر</b><small>استخدام مزود آخر متاح من قائمة النماذج.</small></div></div><input type="hidden" id="aiMode" value="local"><div class="switchrow"><span>تفعيل الوضع المختار</span><div class="sw" id="aiModeEnabled" onclick="toggleSw(this)"></div></div><p class="muted">لن تظهر حالة «متصل» إلا بعد مصافحة WebSocket حقيقية مع Backend Proxy.</p></div><div class="card" id="liveProviderCard"><b>إعداد مزود Gemini Live الآمن</b><label>الاسم</label><input id="lvName" placeholder="Gemini Live"><label>المزود</label><select id="lvProvider"><option value="gemini">Gemini Live</option><option value="openai">OpenAI Realtime</option><option value="custom">Custom Provider</option></select><label>الموديل</label><input id="lvModel" placeholder="gemini-live"><label>رابط Backend Proxy</label><input id="lvBase" placeholder="https://live.example.com"><p class="muted">لا يدخل مفتاح المزود هنا ولا يُحفظ في ESP32. يحفظ المفتاح فقط كمتغير سرّي في خادم Proxy.</p><div class="switchrow"><span>مزود مفعّل</span><div class="sw on" id="lvEnabled" onclick="toggleSw(this)"></div></div><div class="switchrow"><span>يدعم الصوت المباشر</span><div class="sw on" id="lvRealtime" onclick="toggleSw(this)"></div></div><button class="btn full" onclick="saveLive();saveAIMode()">حفظ مزود Live وطريقة التشغيل</button><p class="msg" id="lvMsg"></p></div><button class="btn ghost full" onclick="loadLive()">تحديث المزودات</button></section>

  <!-- ===== MODELS / CHAT PROVIDERS ===== -->
  <section class="screen" id="scr-models">
    <h2>النماذج</h2>
    <p class="sub">إدارة نماذج المحادثة والمفاتيح — تعمل فعلياً مع زر إرسال</p>
    <div class="tabs">
      <button class="on" id="tabModels" onclick="loadProviders()">المزودات والنماذج</button>
      <button onclick="showScreen('scr-engines')">المباشر</button>
      <button onclick="showScreen('scr-devices')">السيرفرات</button>
    </div>
    <div id="providerList"></div>
    <div class="card">
      <label>اسم المزود</label><input id="prName" placeholder="Google Gemini">
      <label>النوع</label>
      <select id="prType" onchange="applyProviderPreset()">
        <option value="gemini">Google Gemini — gemini-2.5-flash</option>
        <option value="openai">OpenAI — gpt-4o-mini</option>
        <option value="groq">Groq — llama-3.1-8b-instant</option>
        <option value="deepseek">DeepSeek — deepseek-chat</option>
        <option value="openrouter">OpenRouter — auto</option>
        <option value="custom">Custom — مخصص</option>
      </select>
      <label>الموديل</label><input id="prModel" placeholder="gemini-2.5-flash">
      <label>رابط القاعدة (Base URL)</label><input id="prBase" placeholder="https://api.openai.com/v1">
      <label>مفتاح API (اتركه فارغاً للإبقاء على المحفوظ عند التعديل)</label><input id="prKey" type="password" placeholder="sk-...">
      <div class="switchrow"><span>مفعّل</span><div class="sw on" id="prEnabled" onclick="toggleSw(this)"></div></div>
      <div class="switchrow"><span>المزود الافتراضي</span><div class="sw" id="prDefault" onclick="toggleSw(this)"></div></div>
      <button class="btn full" style="margin-top:12px" onclick="saveProvider()">حفظ النموذج / المزود</button>
      <p class="msg" id="prMsg"></p>
      <p class="muted">Gemini هنا يعمل عبر واجهة OpenAI-compatible من Google. المفاتيح تُحفظ على SPIFFS داخل الجهاز ولا تُرسل للمتصفح أبداً.</p>
    </div>
  </section>

  <!-- ===== VOICES ===== -->
  <section class="screen" id="scr-voices">
    <h2>الأصوات</h2>
    <p class="sub">إدارة أصوات المساعد — الصوت الفعلي حالياً من متصفحك (TTS)</p>
    <div class="card">
      <label>اختر الصوت</label>
      <div class="statgrid" id="voiceCards">
        <div class="stat" data-v="female-1" data-g="female" onclick="pickVoice(this)" style="cursor:pointer"><span>صوت أنثوي 1 (عالي)</span><b>&#128105;</b></div>
        <div class="stat" data-v="female-2" data-g="female" onclick="pickVoice(this)" style="cursor:pointer"><span>صوت أنثوي 2 (هادئ)</span><b>&#128105;</b></div>
        <div class="stat" data-v="female-3" data-g="female" onclick="pickVoice(this)" style="cursor:pointer"><span>صوت أنثوي 3 (دافئ)</span><b>&#128105;</b></div>
        <div class="stat" data-v="male-1" data-g="male" onclick="pickVoice(this)" style="cursor:pointer"><span>صوت رجالي 1 (عميق)</span><b>&#128104;</b></div>
        <div class="stat" data-v="male-2" data-g="male" onclick="pickVoice(this)" style="cursor:pointer"><span>صوت رجالي 2 (مثالي)</span><b>&#128104;</b></div>
      </div>
      <label>مستوى صوت السماعة (MAX98357A): <span class="rangeval" id="aVolVal">75%</span></label>
      <input type="range" id="aVol" min="0" max="100" value="75" oninput="document.getElementById('aVolVal').textContent=this.value+'%'">
      <label>كسب الميكروفون: <span class="rangeval" id="aGainVal">50</span></label>
      <input type="range" id="aGain" min="0" max="100" value="50" oninput="document.getElementById('aGainVal').textContent=this.value">
      <label>عتبة كشف الصوت VAD: <span class="rangeval" id="aVadVal">450</span></label>
      <input type="range" id="aVad" min="50" max="2000" step="10" value="450" oninput="document.getElementById('aVadVal').textContent=this.value">
      <div class="switchrow"><span>الرد الصوتي (نطق المتصفح)</span><div class="sw on" id="aVoiceResp" onclick="toggleSw(this)"></div></div>
      <div class="switchrow"><span>كلمة الاستيقاظ مفعّلة (حفظ فقط)</span><div class="sw on" id="aWake" onclick="toggleSw(this)"></div></div>
      <div class="row" style="margin-top:14px">
        <button class="btn ghost" onclick="testVoice()">&#9654; اختبار الصوت</button>
        <button class="btn" onclick="saveVoices()">حفظ الصوت &#10003;</button>
      </div>
      <p class="msg" id="vMsg"></p>
      <p class="muted">مستوى السماعة يطبق فوراً على MAX98357A. كسب الميكروفون وVAD يُحفظان في الجهاز ويُستخدمان عند إضافة معالجة صوتية لاحقاً. أسماء الأصوات أعلاه تفضيل محفوظ؛ النطق الفعلي بأصوات متصفحك.</p>
    </div>
  </section>

  <!-- ===== TOOLS ===== -->
  <section class="screen" id="scr-tools">
    <h2>الأدوات والتكاملات</h2>
    <p class="sub">إضافة وتفعيل الأدوات — الحالة الحقيقية من الفيرموير</p>
    <div class="notice">هذه الأدوات غير منفّذة داخل فيرموير ESP32 الحالي (لا توجد محركات Skills/Agent/Browser داخله). تُعرض هنا بشفافيتها الحقيقية بدل مفاتيح وهمية.</div>
    <div class="itemrow"><span class="ic">&#128193;</span><span class="tt"><b>OpenClaw Skills</b><small>مهارات OpenClaw المدمجة</small></span><span class="chk off">&#10005;</span></div>
    <div class="itemrow"><span class="ic">&#128225;</span><span class="tt"><b>Hermes Agent</b><small>وكيل هرمس الذكي</small></span><span class="chk off">&#10005;</span></div>
    <div class="itemrow"><span class="ic">&#127760;</span><span class="tt"><b>Browser Tools</b><small>أدوات المتصفح والويب</small></span><span class="chk off">&#10005;</span></div>
    <div class="itemrow"><span class="ic">&#128452;</span><span class="tt"><b>File Manager</b><small>إدارة الملفات والبيانات على SPIFFS</small></span><span class="chk">&#10003;</span></div>
    <p class="muted">الوحيدة المفعّلة فعلياً: إدارة ملفات SPIFFS (إعدادات ومزودات وسيرفرات). التحكم بالمنزل الذكي من شاشة الأجهزة والشبكات.</p>
    <button class="btn ghost full" onclick="showScreen('scr-devices')">إدارة الأجهزة الذكية</button>
  </section>

  <!-- ===== SECURITY ===== -->
  <section class="screen" id="scr-security">
    <h2>الأمان والصلاحيات</h2>
    <p class="sub">حماية حسابك وإدارة الصلاحيات</p>
    <div class="card">
      <div class="switchrow"><span>&#128274; المصادقة باسم المستخدم وكلمة المرور مفعّلة<br><small class="muted">تتطلب الدخول قبل أي طلب API أو WebSocket — بدون API Token</small></span><div class="sw on" id="secAuth" onclick="toggleSw(this);saveSecurity()"></div></div>
      <div class="switchrow"><span>صلاحيات الأدوات (محفوظة للواجهة)<br><small class="muted">غير مفعّلة برمجياً في الفيرموير</small></span><div class="sw on" onclick="toggleSw(this)"></div></div>
      <div class="switchrow"><span>صلاحيات الأجهزة<br><small class="muted">التحكم بالمنزل عبر خادم Home Assistant</small></span><div class="sw on" onclick="toggleSw(this)"></div></div>
      <div class="switchrow"><span>حماية البيانات والمحادثات<br><small class="muted">المفاتيح لا تخرج من الجهاز للمتصفح</small></span><div class="sw on" onclick="toggleSw(this)"></div></div>
      <div class="switchrow"><span>المصادقة الثنائية (2FA)<br><small class="muted">غير منفّذة في هذا الفيرموير</small></span><div class="sw dis"></div></div>
      <p class="msg" id="secMsg"></p>
      <p class="muted">مستوى الأمان الحالي: <b style="color:var(--green)">مرتفع</b> — دخول باسم مستخدم وكلمة مرور + HTTPS للمزودات (شهادة تحقق مؤقتة Insecure — انظر README).</p>
    </div>
    <button class="btn danger full" onclick="rebootDevice()">&#8635; إعادة تشغيل الجهاز</button>
  </section>

  <!-- ===== DEVICES / SERVERS ===== -->
  <section class="screen" id="scr-devices">
    <h2>الأجهزة والشبكات</h2>
    <p class="sub">ربط الأجهزة الذكية والتحكم فيها</p>
    <div class="tabs">
      <button class="on" onclick="loadServers()">الأجهزة</button>
      <button onclick="showScreen('scr-wifi')">الواي فاي</button>
      <button onclick="loadServers()">الاتصالات</button>
    </div>
    <div id="serverList"></div>
    <div class="card">
      <label>اسم الخادم</label><input id="svName" placeholder="Home Assistant">
      <label>رابط القاعدة</label><input id="svBase" placeholder="http://192.168.1.10:8123">
      <label>رمز API / Token</label><input id="svKey" type="password" placeholder="Long-lived access token">
      <div class="switchrow"><span>مفعّل</span><div class="sw on" id="svEnabled" onclick="toggleSw(this)"></div></div>
      <div class="switchrow"><span>الخادم الافتراضي</span><div class="sw" id="svDefault" onclick="toggleSw(this)"></div></div>
      <div class="row" style="margin-top:12px">
        <button class="btn ghost" onclick="checkServer()">فحص الاتصال</button>
        <button class="btn" onclick="saveServer()">حفظ الخادم</button>
      </div>
      <p class="msg" id="svMsg"></p>
    </div>
    <div class="itemrow"><span class="ic">&#128225;</span><span class="tt"><b>MQTT Broker</b><small>غير منفّذ في الفيرموير الحالي</small></span><span class="chk off">&#10005;</span></div>
    <div class="itemrow"><span class="ic">&#128268;</span><span class="tt"><b>ESP32 Device</b><small>هذا الجهاز — TOKML AI SMART</small></span><span class="chk">&#10003;</span></div>
    <div class="card">
      <label>تنفيذ إجراء Home Assistant</label>
      <input id="haDomain" placeholder="light" style="margin-bottom:8px">
      <input id="haService" placeholder="turn_on" style="margin-bottom:8px">
      <input id="haEntity" placeholder="light.living_room">
      <button class="btn full" style="margin-top:10px" onclick="homeAction()">تنفيذ الإجراء</button>
      <p class="msg" id="haMsg"></p>
    </div>
  </section>

  <!-- ===== WIFI ===== -->
  <section class="screen" id="scr-wifi">
    <h2>Wi-Fi</h2>
    <p class="sub">أدخل بيانات الشبكة للمتابعة</p>
    <div class="robot" style="width:210px;height:185px">
      <div class="ant a1"></div><div class="ant a2"></div>
      <div class="eyes"><div class="eye"></div><div class="eye"></div></div>
      <div class="mouth"></div>
    </div>
    <p class="sub" style="font-size:15px;color:#dbeafe">أهلاً.. أنا TOKML<br>خلينا نوصل بالإنترنت</p>
    <div class="card">
      <label>اسم الشبكة (SSID)</label>
      <input id="wSsid" placeholder="MyWiFi">
      <label>كلمة المرور</label>
      <div class="row" style="align-items:center">
        <input id="wPass" type="password" placeholder="••••••••">
        <button class="btn ghost small" style="flex:0 0 auto" onclick="togglePass()">&#128065;</button>
      </div>
      <div class="switchrow"><span>الاتصال التلقائي</span><div class="sw on" id="wAuto" onclick="toggleSw(this)"></div></div>
      <details>
        <summary>الإعدادات المتقدمة (IP ثابت)</summary>
        <div class="switchrow"><span>استخدام IP ثابت</span><div class="sw" id="wStatic" onclick="toggleSw(this)"></div></div>
        <label>IP Address</label><input id="wIp" placeholder="192.168.1.50">
        <label>Gateway</label><input id="wGw" placeholder="192.168.1.1">
        <label>Subnet</label><input id="wSubnet" placeholder="255.255.255.0">
        <label>DNS 1</label><input id="wDns1" placeholder="8.8.8.8">
        <label>DNS 2</label><input id="wDns2" placeholder="8.8.4.4">
      </details>
      <button class="btn full" onclick="saveWifi()">&#128225; اتصال الآن</button>
      <button class="btn ghost full" onclick="retryWifiConnection()">إعادة محاولة الاتصال</button>
      <p class="msg" id="wMsg"></p>
      <p class="muted" id="wCurrent">الحالة: --</p>
      <p class="muted">عنوان نقطة الوصول AP: <b id="wApIp">--</b></p>
      <p class="muted">بوابة الراوتر: <b id="wRouterIp">--</b></p>
    </div>
    <div class="footbtns">
      <button class="btn ghost" onclick="showScreen('scr-home')">الرئيسية</button>
      <button class="btn ghost" onclick="showScreen('scr-advanced')">معلومات الجهاز</button>
      <button class="btn ghost" onclick="rebootDevice()">إعادة تعيين</button>
    </div>
  </section>

  <!-- ===== SLEEP / WAKE ===== -->
  <section class="screen" id="scr-sleep"><h2>النوم والاستيقاظ</h2><p class="sub">التعبيرات تعمل تلقائيًا حسب حالة الجهاز</p><div class="card"><label>مدة الخمول قبل النوم</label><select id="sleepTimeout"><option value="30000">30 ثانية</option><option value="60000">دقيقة واحدة</option><option value="120000">دقيقتان</option><option value="300000">5 دقائق</option><option value="600000">10 دقائق</option><option value="custom">مدة مخصصة</option></select><input id="sleepCustom" type="number" min="30" max="3600" placeholder="الثواني المخصصة" style="display:none;margin-top:8px"><label>Wake Word</label><input id="wakeWord" value="TOKML" placeholder="TOKML أو توكمل أو يا توكمل"><p class="muted">يمكن إدخال أكثر من كلمة مفصولة بفاصلة. الكشف الحقيقي يعتمد على محرك Wake Word الموجود في Firmware.</p><label>حساسية Wake Word: <span class="rangeval" id="wakeVal">70%</span></label><input id="wakeSensitivity" type="range" min="0" max="100" value="70" oninput="$('wakeVal').textContent=this.value+'%'"><label>حساسية VAD: <span class="rangeval" id="vadVal2">450</span></label><input id="vadSensitivity" type="range" min="50" max="2000" step="10" value="450" oninput="$('vadVal2').textContent=this.value"><div class="switchrow"><span>تشغيل وضع النوم</span><div class="sw on" id="sleepEnabled" onclick="toggleSw(this)"></div></div><div class="switchrow"><span>تقليل الضوضاء</span><div class="sw on" id="noiseReduction" onclick="toggleSw(this)"></div></div><button class="btn full" onclick="saveSleepPreview()">حفظ إعدادات النوم والاستيقاظ</button><p class="msg" id="sleepMsg"></p></div><div class="card"><b>حالات الروبوت التلقائية</b><div class="row" style="margin-top:10px"><button class="btn ghost" onclick="previewRobotState('listening')">استماع</button><button class="btn ghost" onclick="previewRobotState('thinking')">تفكير</button></div><div class="row" style="margin-top:8px"><button class="btn ghost" onclick="previewRobotState('happy')">سعادة</button><button class="btn ghost" onclick="previewRobotState('sleeping')">نوم</button></div></div></section>

  <!-- ===== SMART HOME MAP ===== -->
  <section class="screen" id="scr-smart-home"><h2>Smart Home</h2><p class="sub">مخطط المنزل والحالات الواردة من التكاملات</p><div class="notice">البيانات المعروضة في المعاينة تجريبية. في Firmware الحقيقي لا تظهر حالة الجهاز إلا بعد وصولها من Home Assistant أو MQTT أو GPIO أو Bluetooth.</div><div class="card"><div class="roomgrid" id="roomGrid"><div class="room sel" data-room="living" onclick="selectRoom(this)"><b>غرفة المعيشة</b><small>3 أجهزة · متصلة</small></div><div class="room" data-room="bed" onclick="selectRoom(this)"><b>غرفة النوم</b><small>2 جهاز · متصلة</small></div><div class="room" data-room="kitchen" onclick="selectRoom(this)"><b>المطبخ</b><small>1 جهاز · متصل</small></div><div class="room" data-room="office" onclick="selectRoom(this)"><b>المكتب</b><small>غير متصل</small></div></div><div id="deviceList" style="margin-top:12px"><div class="device"><span>إضاءة غرفة المعيشة</span><span class="dstate">● تعمل</span></div><div class="device"><span>مكيف الهواء</span><span class="dstate">● متصل</span></div><div class="device off"><span>التلفاز الذكي</span><span class="dstate">● متوقف</span></div></div></div><div class="card"><label>مصدر التكامل</label><select id="homeSource"><option>Home Assistant</option><option>MQTT</option><option>GPIO</option><option>Bluetooth</option></select><label>حالة الاتصال</label><div class="stat"><span>الحالة الحالية</span><b style="color:var(--green)">متصل تجريبيًا</b></div></div></section>

  <!-- ===== ADVANCED ===== -->
  <section class="screen" id="scr-advanced">
    <h2>الإعدادات المتقدمة</h2>
    <p class="sub">الشبكة، النظام، النسخ الاحتياطي</p>
    <div class="card">
      <div class="switchrow"><span>وضع التصحيح Debug<br><small class="muted">سجلات إضافية في Serial</small></span><div class="sw" id="advDebug" onclick="toggleSw(this);saveAdvanced()"></div></div>
      <div class="switchrow"><span>النسخ الاحتياطي التلقائي<br><small class="muted">غير منفّذ — احفظ نسخة من مفاتيحك يدوياً</small></span><div class="sw dis"></div></div>
    </div>
    <div class="card">
      <label>معلومات الجهاز</label>
      <pre id="sysInfo">--</pre>
      <button class="btn ghost full" onclick="loadSystemInfo()">&#8635; تحديث المعلومات</button>
    </div>
    <button class="btn danger full" onclick="factoryReset()">إعادة تعيين المصنع (حذف كل الإعدادات)</button>
    <p class="msg" id="advMsg"></p>
  </section>

</div>

<script>
let AUTH_USER = "";
let AUTH_PASS = "";
let ws = null, wsReady = false, lastAnswer = "", settingsCache = null;
let voiceGender = "female", voicePreset = "female-1";
let historyStack = ["scr-auth"];
const $ = id => document.getElementById(id);

async function api(path, method = "GET", body = null) {
  const options = { method, credentials: "same-origin", headers: { "Content-Type": "application/json" } };
  if (body !== null) options.body = JSON.stringify(body);
  const r = await fetch(path, options);
  let data = {}; try { data = await r.json(); } catch(e) {}
  if (r.status === 401) { showAuth("انتهت الجلسة — أدخل اسم المستخدم وكلمة المرور من جديد"); throw new Error("Unauthorized"); }
  if (!r.ok) throw new Error(data.error || ("Request failed: " + r.status));
  return data;
}
function showAuth(msg) {
  if (ws) { ws.onclose = null; try { ws.close(); } catch (e) {} ws = null; }
  wsReady = false;
  AUTH_PASS = "";
  if ($("passInput")) $("passInput").value = "";
  document.querySelectorAll(".screen").forEach(s => s.classList.remove("active"));
  $("scr-auth").classList.add("active");
  if (msg) $("authMsg").textContent = msg;
}
function showScreen(id) {
  document.querySelectorAll(".screen").forEach(s => s.classList.remove("active"));
  $(id).classList.add("active");
  if (historyStack[historyStack.length - 1] !== id) historyStack.push(id);
  window.scrollTo(0, 0);
  if (id === "scr-home") loadHomeStatus(false);
  if (id === "scr-models") loadProviders();
  if (id === "scr-engines") { loadLive(); loadAIMode(); }
  if (id === "scr-devices") loadServers();
  if (id === "scr-wifi") loadWifi();
  if (id === "scr-personality") loadPersonality();
  if (id === "scr-home") loadAIMode();
  if (id === "scr-voices") loadVoices();
  if (id === "scr-security") loadSecurity();
  if (id === "scr-advanced") loadSystemInfo();
}
function goBack() {
  if (historyStack.length > 1) historyStack.pop();
  const prev = historyStack[historyStack.length - 1] || "scr-home";
  document.querySelectorAll(".screen").forEach(s => s.classList.remove("active"));
  $(prev).classList.add("active");
}
function toggleSw(el) { el.classList.toggle("on"); }
function swVal(id) { return $(id).classList.contains("on"); }
function setSw(id, v) { $(id).classList.toggle("on", !!v); }
function esc(s) { const d = document.createElement("div"); d.textContent = s == null ? "" : String(s); return d.innerHTML; }

async function authenticate() {
  AUTH_USER = $("userInput").value.trim();
  AUTH_PASS = $("passInput").value;
  $("authMsg").textContent = "جارٍ الاتصال..."; $("authMsg").className = "msg";
  try {
    const loginResult = await api("/api/login", "POST", { username: AUTH_USER, password: AUTH_PASS });
    if (!loginResult || loginResult.success !== true) throw new Error(loginResult && loginResult.error ? loginResult.error : "لم يتم إنشاء الجلسة");
    // This second request proves that the browser retained and returned the session cookie.
    await api("/api/system");
    $("authMsg").textContent = "تم الاتصال بنجاح";
    $("authMsg").className = "msg ok";
    historyStack = ["scr-home"];
    showScreen("scr-home");
    connectWebSocket();
    loadSettingsCache();
  } catch (e) {
    $("authMsg").textContent = "فشل الاتصال: " + e.message; $("authMsg").className = "msg err";
  }
}
async function loadSettingsCache() {
  try { settingsCache = await api("/api/settings"); } catch(e) {}
}

function addLog(cls, text) {
  const log = $("chatLog");
  const div = document.createElement("div"); div.className = cls; div.textContent = text;
  log.appendChild(div); log.scrollTop = log.scrollHeight;
}
async function sendChat() {
  const text = $("chatInput").value.trim(); if (!text) return;
  $("chatInput").value = "";
  addLog("u", "أنت: " + text);
  setReady("يفكر...", false);
  $("robotFace").classList.add("speaking");
  try {
    const data = await api("/api/chat", "POST", { message: text });
    const answer = data.message || data.error || "(لا رد)";
    lastAnswer = answer;
    addLog("a", "TOKML: " + answer);
    if (settingsCache && settingsCache.audio && settingsCache.audio.voiceResponseEnabled) speakText(answer);
  } catch (e) {
    addLog("sys", "خطأ: " + e.message);
  }
  $("robotFace").classList.remove("speaking");
  setReady("جاهز للاستماع", true);
}
function setConnectionStatus(label, kind){const el=$('connectionStatus');if(!el)return;el.textContent=label;el.className='connection-status '+(kind||'');}
async function syncConnectionStatus(wifi){
  if(!wifi){setConnectionStatus('غير متصل','offline');return;}
  if(selectedAIMode==='gemini_live'){
    try{
      const live=await api('/api/live/status');
      if(live.connected){setConnectionStatus('متصل بـ Gemini Live','live');}
      else{setConnectionStatus(live.error?'Live غير متصل: '+live.error:'Live غير متصل','offline');}
    }catch(e){setConnectionStatus('Live غير متصل','offline');}
  }else{setConnectionStatus('متصل محليًا','');}
}
function setReady(t, on) {
  const rf=$("robotFace"); if(rf && t.includes('استماع')) rf.classList.add('listening');
  const modeClass=(t.includes('Gemini')?'live':'');
  $("readyText").textContent = t;
  $("readyDot").style.background = on ? "var(--green)" : "var(--pink)";
  $("readyDot").style.boxShadow = on ? "0 0 12px var(--green)" : "0 0 12px var(--pink)";
  $("wave").classList.toggle("live", on); $("wave2").classList.toggle("live", on);
}
function speakText(text) {
  try {
    const u = new SpeechSynthesisUtterance(text);
    u.lang = (settingsCache && settingsCache.personality && settingsCache.personality.language === "en") ? "en-US" : "ar-SA";
    const vs = speechSynthesis.getVoices();
    const pref = vs.find(v => v.lang && v.lang.startsWith(u.lang.startsWith("ar") ? "ar" : "en"));
    if (pref) u.voice = pref;
    speechSynthesis.cancel(); speechSynthesis.speak(u);
  } catch(e) {}
}
function speakLast() { if (lastAnswer) speakText(lastAnswer); }
function testVoice() { speakText("مرحباً، أنا TOKML، المساعد الذكي المتطور. كيف أستطيع مساعدتك اليوم؟"); }

let recog = null, listening = false;
function toggleMic() {
  const SR = window.SpeechRecognition || window.webkitSpeechRecognition;
  if (!SR) { addLog("sys", "المتصفح لا يدعم التعرف الصوتي — جرّب Chrome أو اكتب رسالتك. (صوت ميكروفون ESP32 المباشر غير منفّذ بعد)"); return; }
  if (listening && recog) { recog.stop(); return; }
  recog = new SR(); recog.lang = "ar-SA"; recog.interimResults = false;
  recog.onstart = () => { listening = true; $("micBtn").classList.add("on"); setReady("أستمع إليك...", false); };
  recog.onend = () => { listening = false; $("micBtn").classList.remove("on"); setReady("جاهز للاستماع", true); };
  recog.onerror = e => addLog("sys", "خطأ ميكروفون: " + e.error);
  recog.onresult = e => {
    const t = e.results[0][0].transcript;
    $("chatInput").value = t; sendChat();
  };
  recog.start();
}

async function loadHomeStatus(manual) {
  try {
    const d = await api("/api/system");
    $("stWifi").textContent = d.wifiConnected ? "متصل" : "غير متصل";
    syncConnectionStatus(!!d.wifiConnected);
    $("stHeap").textContent = Math.round((d.freeHeap || 0) / 1024) + " KB";
    $("stUptime").textContent = Math.round((d.uptime || 0) / 60) + " دقيقة";
    $("topPill").innerHTML = "IP: <b>" + esc(location.hostname) + "</b>";
    if (manual) addLog("sys", "تم تحديث الحالة");
  } catch(e) {}
  try {
    const s = await api("/api/sensors");
    $("stPresence").textContent = s.presenceDetected ? "موجود" : "غير موجود";
  } catch(e) {}
}

/* Personality */
let selectedAvatar = 'TOKML', personalityPreviewTimer = null;
function setGender(g){voiceGender=g;$('pGenderM').classList.toggle('on',g==='male');$('pGenderF').classList.toggle('on',g==='female');}
function pickAvatar(el){document.querySelectorAll('#avatarRow .person-card').forEach(a=>a.classList.remove('sel'));el.classList.add('sel');selectedAvatar=el.dataset.av;$('pName').value=selectedAvatar;const prompts={TOKML:'أنت TOKML، مساعد ذكي وودود يتحدث العربية بطلاقة.',Nova:'أنت Nova، مساعدة ذكية مرحة وسريعة.',Aura:'أنت Aura، مساعدة هادئة وحكيمة.',Titan:'أنت Titan، مساعد قوي ومنظم.',Luna:'أنت Luna، مساعدة لطيفة وحنونة.'};$('pPrompt').value=prompts[selectedAvatar]||'';applyPersonPreview();}
function applyPersonPreview(){const f=$('personPreview');if(!f)return;f.className='preview-face botface '+selectedAvatar.toLowerCase();f.style.setProperty('--eye',$('pEyeColor').value);f.style.setProperty('--light',$('pLightColor').value);const m=$('pMouth').value;f.querySelector('.botmouth').style.borderTop=m==='line'?'2px solid var(--light)':'0';f.querySelector('.botmouth').style.height=m==='talk'?'18px':m==='soft'?'4px':'8px';const home=$('robotFace');if(home){home.dataset.personality=selectedAvatar;home.style.setProperty('--eye',$('pEyeColor').value);home.style.setProperty('--light',$('pLightColor').value);}}
function previewPersonality(){applyPersonPreview();$('pMsg').textContent='هذه معاينة قبل الحفظ؛ اضغط حفظ التغييرات لتطبيقها على الشاشة الرئيسية.';$('pMsg').className='msg ok';const f=$('personPreview');f.classList.add('waking');clearTimeout(personalityPreviewTimer);personalityPreviewTimer=setTimeout(()=>f.classList.remove('waking'),900);}
async function loadPersonality(){try{const d=await api('/api/settings');settingsCache=d;const p=d.personality||{};$('pName').value=p.name||'TOKML';$('pPrompt').value=p.systemPrompt||p.description||'';$('pLang').value=p.language||'ar';$('pTemp').value=p.temperature!=null?p.temperature:.7;$('pTempVal').textContent=(+$('pTemp').value).toFixed(1);setGender(p.voiceGender||'female');selectedAvatar=p.voicePreset||'TOKML';const card=document.querySelector('#avatarRow .person-card[data-av="'+selectedAvatar+'"]');if(card)pickAvatar(card);$('pEyeColor').value=p.eyeColor||'#67e8f9';$('pLightColor').value=p.lightColor||'#a78bfa';$('pMouth').value=p.mouthShape||'smile';applyPersonPreview();}catch(e){$('pMsg').textContent=e.message;$('pMsg').className='msg err';}}
async function savePersonality(){applyPersonPreview();$('pMsg').textContent='جارٍ الحفظ...';try{await api('/api/settings','PUT',{personality:{name:$('pName').value.trim(),description:$('pPrompt').value,systemPrompt:$('pPrompt').value,language:$('pLang').value,temperature:parseFloat($('pTemp').value),voiceGender:voiceGender,voicePreset:selectedAvatar,eyeColor:$('pEyeColor').value,lightColor:$('pLightColor').value,mouthShape:$('pMouth').value}});settingsCache=await api('/api/settings');$('pMsg').textContent='تم حفظ الشخصية وتطبيقها على الشاشة الرئيسية';$('pMsg').className='msg ok';}catch(e){$('pMsg').textContent=e.message;$('pMsg').className='msg err';}}
function resetPersonality(){selectedAvatar='TOKML';$('pName').value='TOKML';$('pPrompt').value='';$('pEyeColor').value='#67e8f9';$('pLightColor').value='#a78bfa';$('pMouth').value='smile';setGender('female');applyPersonPreview();$('pMsg').textContent='تمت إعادة القيم الافتراضية — اضغط حفظ للتطبيق';}

/* Assistant mode routing */
let selectedAIMode='local', homeLiveTimer=null;
function selectAIMode(el){document.querySelectorAll('#aiModeCards .modecard').forEach(x=>x.classList.remove('sel'));el.classList.add('sel');selectedAIMode=el.dataset.mode;$('aiMode').value=selectedAIMode;setSw('aiModeEnabled',selectedAIMode!=='local');}
function applyHomeMode(mode){if(mode==='gemini_live'){syncConnectionStatus(settingsCache&&settingsCache.wifiConnected!==false);setReady('Gemini Live بانتظار الاتصال الحقيقي',false);}else{endHomeLive();setConnectionStatus('متصل محليًا','');setReady('جاهز للاستماع',true);}}
async function loadAIMode(){try{const d=await api('/api/settings');settingsCache=d;const mode=d.aiMode||'local';selectedAIMode=mode;$('aiMode').value=mode;document.querySelectorAll('#aiModeCards .modecard').forEach(x=>x.classList.toggle('sel',x.dataset.mode===mode));setSw('aiModeEnabled',mode!=='local');applyHomeMode(mode);}catch(e){}}
async function saveAIMode(){const mode=$('aiMode').value;try{await api('/api/settings','PUT',{aiMode:swVal('aiModeEnabled')?mode:'local',enableLiveAI:swVal('aiModeEnabled')});await loadSettingsCache();applyHomeMode(swVal('aiModeEnabled')?mode:'local');$('lvMsg').textContent='تم حفظ طريقة التشغيل؛ الشخصية الرئيسية ستعرض الحالة الجديدة';$('lvMsg').className='msg ok';}catch(e){$('lvMsg').textContent=e.message;$('lvMsg').className='msg err';}}
async function startHomeLive(){if(selectedAIMode!=='gemini_live'){addLog('sys','فعّل Gemini Live أولاً من إعدادات محركات الذكاء الاصطناعي');return;}try{setConnectionStatus('جارٍ الاتصال بـ Live...','offline');const d=await api('/api/live/session','POST',{});if(!d.success){throw new Error(d.error||'فشل بدء جلسة Live');}for(let i=0;i<10;i++){await new Promise(r=>setTimeout(r,500));const s=await api('/api/live/status');if(s.connected){const r=$('robotFace');r.className='robot listening';setConnectionStatus('متصل بـ Gemini Live','live');setReady('Gemini Live يستمع...',false);return;}if(s.error){throw new Error(s.error);}}throw new Error('انتهت مهلة الاتصال بالخادم');}catch(e){setConnectionStatus('Live غير متصل','offline');setReady('Gemini Live غير متصل',false);addLog('sys','خطأ Live: '+e.message);}}
function endHomeLive(){const r=$('robotFace');if(r)r.className='robot';api('/api/live/status').then(d=>{if(d.connected)setConnectionStatus('متصل بـ Gemini Live','live');else setConnectionStatus('Live غير متصل','offline');}).catch(()=>setConnectionStatus('Live غير متصل','offline'));if(selectedAIMode==='gemini_live')setReady('Gemini Live غير متصل',false);}

/* Providers */
const PRESETS = {
  gemini:     { name: "Google Gemini", model: "gemini-2.5-flash", base: "https://generativelanguage.googleapis.com/v1beta/openai" },
  openai:     { name: "OpenAI", model: "gpt-4o-mini", base: "https://api.openai.com/v1" },
  groq:       { name: "Groq", model: "llama-3.1-8b-instant", base: "https://api.groq.com/openai/v1" },
  deepseek:   { name: "DeepSeek", model: "deepseek-chat", base: "https://api.deepseek.com/v1" },
  openrouter: { name: "OpenRouter", model: "auto", base: "https://openrouter.ai/api/v1" },
  custom:     { name: "Custom Provider", model: "", base: "" }
};
let editingProviderId = "";
function applyProviderPreset() {
  const p = PRESETS[$("prType").value]; if (!p) return;
  if (!editingProviderId) $("prName").value = p.name;
  $("prModel").value = p.model; $("prBase").value = p.base;
}
async function loadProviders() {
  try {
    const d = await api("/api/providers");
    const box = $("providerList"); box.innerHTML = "";
    (d.providers || []).forEach(pr => {
      const row = document.createElement("div"); row.className = "itemrow";
      row.innerHTML = '<span class="ic">' + esc((pr.name || "?").substring(0,1)) + '</span>' +
        '<span class="tt"><b>' + esc(pr.name) + (pr.isDefault ? ' ★' : '') + '</b><small>' + esc(pr.type) + ' · ' + esc(pr.model) + '<br>' + esc(pr.baseUrl || "") + '</small></span>' +
        '<span class="chk ' + (pr.enabled ? '' : 'off') + '">' + (pr.enabled ? '&#10003;' : '&#10005;') + '</span>' +
        '<button class="btn ghost small" onclick="editProvider(\'' + esc(pr.id) + '\')">تعديل</button>' +
        '<button class="btn ghost small" onclick="selectProvider(\'' + esc(pr.id) + '\')">افتراضي</button>' +
        '<button class="btn danger small" onclick="deleteProvider(\'' + esc(pr.id) + '\')">حذف</button>';
      box.appendChild(row);
    });
    if (!(d.providers || []).length) box.innerHTML = '<p class="muted">لا يوجد مزود بعد — أضف واحداً بالأسفل (مثال: Gemini بمفتاح مجاني).</p>';
    window._providers = d.providers || [];
  } catch(e) { $("prMsg").textContent = e.message; $("prMsg").className = "msg err"; }
}
function editProvider(id) {
  const pr = (window._providers || []).find(x => x.id === id); if (!pr) return;
  editingProviderId = id;
  $("prName").value = pr.name || ""; $("prType").value = pr.type || "custom";
  $("prModel").value = pr.model || ""; $("prBase").value = pr.baseUrl || "";
  $("prKey").value = ""; $("prKey").placeholder = pr.hasApiKey ? "•••• محفوظ — فارغ للإبقاء" : "sk-...";
  setSw("prEnabled", pr.enabled); setSw("prDefault", pr.isDefault);
  window.scrollTo(0, document.body.scrollHeight);
}
async function saveProvider() {
  $("prMsg").textContent = "جارٍ الحفظ..."; $("prMsg").className = "msg";
  try {
    const body = {
      id: editingProviderId || ("prov-" + Date.now()),
      name: $("prName").value.trim(), provider: $("prType").value,
      model: $("prModel").value.trim(), baseUrl: $("prBase").value.trim(),
      apiKey: $("prKey").value.trim(), enabled: swVal("prEnabled"), isDefault: swVal("prDefault")
    };
    if (!body.name || !body.model || !body.baseUrl) throw new Error("الاسم والموديل والرابط مطلوبة");
    await api("/api/providers", "POST", body);
    editingProviderId = ""; $("prKey").value = "";
    $("prMsg").textContent = "تم حفظ المزود"; $("prMsg").className = "msg ok";
    loadProviders();
  } catch(e) { $("prMsg").textContent = e.message; $("prMsg").className = "msg err"; }
}
async function deleteProvider(id) {
  if (!confirm("حذف هذا المزود؟")) return;
  try { await api("/api/providers?id=" + encodeURIComponent(id), "DELETE"); loadProviders(); } catch(e) { alert(e.message); }
}
async function selectProvider(id) {
  try { await api("/api/providers/select", "POST", { id }); loadProviders(); } catch(e) { alert(e.message); }
}

/* Live providers */
let editingLiveId = "";
const LIVE_PRESETS = {
  gemini: { name: "Gemini Live", model: "gemini-2.5-flash", base: "https://live.example.com" },
  openai: { name: "OpenAI Realtime", model: "gpt-4o-realtime-preview", base: "https://live.example.com" },
  custom: { name: "Custom Provider", model: "", base: "" }
};
function applyLivePreset() {
  const p = LIVE_PRESETS[$("lvProvider").value]; if (!p) return;
  if (!editingLiveId) $("lvName").value = p.name;
  $("lvModel").value = p.model; $("lvBase").value = p.base;
}
async function loadLive() {
  try {
    const d = await api("/api/live-providers");
    const box = $("liveList"); box.innerHTML = "";
    (d.providers || []).forEach(pr => {
      const row = document.createElement("div"); row.className = "itemrow";
      row.innerHTML = '<span class="ic">' + esc((pr.name || "?").substring(0,1)) + '</span>' +
        '<span class="tt"><b>' + esc(pr.name) + (pr.isDefault ? ' ★' : '') + '</b><small>' + esc(pr.type) + ' · ' + esc(pr.model) + '</small></span>' +
        '<span class="chk ' + (pr.enabled ? '' : 'off') + '">' + (pr.enabled ? '&#10003;' : '&#10005;') + '</span>' +
        '<button class="btn ghost small" onclick="editLive(\'' + esc(pr.id) + '\')">تعديل</button>' +
        '<button class="btn danger small" onclick="deleteLive(\'' + esc(pr.id) + '\')">حذف</button>';
      box.appendChild(row);
    });
    if (!(d.providers || []).length) box.innerHTML = '<p class="muted">لا يوجد محرك مباشر بعد.</p>';
    window._liveProviders = d.providers || [];
  } catch(e) { $("lvMsg").textContent = e.message; $("lvMsg").className = "msg err"; }
}
function editLive(id) {
  const pr = (window._liveProviders || []).find(x => x.id === id); if (!pr) return;
  editingLiveId = id;
  $("lvName").value = pr.name || ""; $("lvProvider").value = pr.type || "custom";
  $("lvModel").value = pr.model || ""; $("lvBase").value = pr.baseUrl || "";
  setSw("lvEnabled", pr.enabled); setSw("lvDefault", pr.isDefault); setSw("lvRealtime", pr.supportsRealtime);
}
async function saveLive() {
  $("lvMsg").textContent = "جارٍ الحفظ..."; $("lvMsg").className = "msg";
  try {
    await api("/api/live-providers", "POST", {
      id: editingLiveId || ("live-" + Date.now()),
      name: $("lvName").value.trim(), provider: $("lvProvider").value,
      model: $("lvModel").value.trim(), baseUrl: $("lvBase").value.trim(),
      enabled: swVal("lvEnabled"), isDefault: swVal("lvDefault"),
      supportsRealtime: swVal("lvRealtime"), supportsAudioInput: true, supportsAudioOutput: true
    });
    editingLiveId = "";
    $("lvMsg").textContent = "تم حفظ المحرك"; $("lvMsg").className = "msg ok";
    loadLive();
  } catch(e) { $("lvMsg").textContent = e.message; $("lvMsg").className = "msg err"; }
}
async function deleteLive(id) {
  if (!confirm("حذف هذا المحرك؟")) return;
  try { await api("/api/live-providers?id=" + encodeURIComponent(id), "DELETE"); loadLive(); } catch(e) { alert(e.message); }
}

/* Voices */
function pickVoice(el) {
  document.querySelectorAll("#voiceCards .stat").forEach(c => c.style.borderColor = "rgba(34,211,238,.5)");
  el.style.borderColor = "var(--pink)";
  voicePreset = el.dataset.v; voiceGender = el.dataset.g;
}
async function loadVoices() {
  try {
    const d = await api("/api/settings"); settingsCache = d;
    const a = d.audio || {}, p = d.personality || {};
    $("aVol").value = a.volume != null ? a.volume : 75; $("aVolVal").textContent = $("aVol").value + "%";
    $("aGain").value = a.microphoneGain != null ? a.microphoneGain : 50; $("aGainVal").textContent = $("aGain").value;
    $("aVad").value = a.vadThreshold != null ? a.vadThreshold : 450; $("aVadVal").textContent = $("aVad").value;
    setSw("aVoiceResp", a.voiceResponseEnabled !== false);
    setSw("aWake", a.wakeWordEnabled !== false);
    voicePreset = p.voicePreset || "female-1"; voiceGender = p.voiceGender || "female";
    document.querySelectorAll("#voiceCards .stat").forEach(c => {
      c.style.borderColor = (c.dataset.v === voicePreset) ? "var(--pink)" : "rgba(34,211,238,.5)";
    });
  } catch(e) { $("vMsg").textContent = e.message; $("vMsg").className = "msg err"; }
}
async function saveVoices() {
  $("vMsg").textContent = "جارٍ الحفظ..."; $("vMsg").className = "msg";
  try {
    await api("/api/settings", "PUT", {
      audio: { volume: parseInt($("aVol").value), microphoneGain: parseInt($("aGain").value),
               vadThreshold: parseInt($("aVad").value), voiceResponseEnabled: swVal("aVoiceResp"), wakeWordEnabled: swVal("aWake") },
      personality: { voiceGender: voiceGender, voicePreset: voicePreset }
    });
    $("vMsg").textContent = "تم حفظ إعدادات الصوت"; $("vMsg").className = "msg ok";
    loadSettingsCache();
  } catch(e) { $("vMsg").textContent = e.message; $("vMsg").className = "msg err"; }
}

/* Servers / Home */
let editingServerId = "";
async function loadServers() {
  try {
    const d = await api("/api/servers");
    const box = $("serverList"); box.innerHTML = "";
    (d.servers || []).forEach(s => {
      const row = document.createElement("div"); row.className = "itemrow";
      row.innerHTML = '<span class="ic">&#127968;</span>' +
        '<span class="tt"><b>' + esc(s.name) + (s.isDefault ? ' ★' : '') + '</b><small>' + esc(s.baseUrl || "") + '</small></span>' +
        '<span class="chk ' + (s.enabled ? '' : 'off') + '">' + (s.enabled ? '&#10003;' : '&#10005;') + '</span>' +
        '<button class="btn ghost small" onclick="editServer(\'' + esc(s.id) + '\')">تعديل</button>' +
        '<button class="btn danger small" onclick="deleteServer(\'' + esc(s.id) + '\')">حذف</button>';
      box.appendChild(row);
    });
    if (!(d.servers || []).length) box.innerHTML = '<p class="muted">لا يوجد خادم منزل بعد — أضف Home Assistant بالأسفل.</p>';
    window._servers = d.servers || [];
  } catch(e) { $("svMsg").textContent = e.message; $("svMsg").className = "msg err"; }
}
function editServer(id) {
  const s = (window._servers || []).find(x => x.id === id); if (!s) return;
  editingServerId = id;
  $("svName").value = s.name || ""; $("svBase").value = s.baseUrl || ""; $("svKey").value = "";
  setSw("svEnabled", s.enabled); setSw("svDefault", s.isDefault);
}
async function saveServer() {
  $("svMsg").textContent = "جارٍ الحفظ..."; $("svMsg").className = "msg";
  try {
    await api("/api/servers", "POST", {
      id: editingServerId || ("srv-" + Date.now()),
      name: $("svName").value.trim() || "Home Assistant", type: "homeassistant",
      baseUrl: $("svBase").value.trim(), apiKey: $("svKey").value.trim(),
      enabled: swVal("svEnabled"), isDefault: swVal("svDefault")
    });
    editingServerId = ""; $("svKey").value = "";
    $("svMsg").textContent = "تم حفظ الخادم"; $("svMsg").className = "msg ok";
    loadServers();
  } catch(e) { $("svMsg").textContent = e.message; $("svMsg").className = "msg err"; }
}
async function deleteServer(id) {
  if (!confirm("حذف هذا الخادم؟")) return;
  try { await api("/api/servers?id=" + encodeURIComponent(id), "DELETE"); loadServers(); } catch(e) { alert(e.message); }
}
async function checkServer() {
  $("svMsg").textContent = "جارٍ فحص الاتصال..."; $("svMsg").className = "msg";
  try {
    const d = await api("/api/servers/check", "POST", {});
    $("svMsg").textContent = d.success ? "الاتصال بالخادم ناجح" : ("فشل: " + (d.error || ""));
    $("svMsg").className = "msg " + (d.success ? "ok" : "err");
  } catch(e) { $("svMsg").textContent = e.message; $("svMsg").className = "msg err"; }
}
async function homeAction() {
  $("haMsg").textContent = "جارٍ التنفيذ..."; $("haMsg").className = "msg";
  try {
    const d = await api("/api/home/action", "POST", {
      domain: $("haDomain").value.trim(), service: $("haService").value.trim(), entity_id: $("haEntity").value.trim()
    });
    $("haMsg").textContent = d.success ? "تم تنفيذ الإجراء" : ("فشل: " + (d.error || ""));
    $("haMsg").className = "msg " + (d.success ? "ok" : "err");
  } catch(e) { $("haMsg").textContent = e.message; $("haMsg").className = "msg err"; }
}

/* WiFi */
function togglePass() { const i = $("wPass"); i.type = i.type === "password" ? "text" : "password"; }
async function loadWifi() {
  try {
    const d = await api("/api/wifi");
    $("wCurrent").textContent = "الحالة: " + (d.connected ? "متصل بـ " + (d.ssid || "") : "غير متصل") + " · IP المحطة: " + (d.ip || "--") + " · RSSI: " + (d.rssi || 0);
    $("wApIp").textContent = d.apIP || "--";
    $("wRouterIp").textContent = d.routerIP || "--";
  } catch(e) {}
  try {
    const s = await api("/api/settings");
    const w = (s.wifi || {});
    if (document.activeElement !== $("wSsid")) $("wSsid").value = w.ssid || "";
    setSw("wAuto", w.autoConnect !== false); setSw("wStatic", w.useStaticIP);
    $("wIp").value = w.ipAddress || ""; $("wGw").value = w.gateway || "";
    $("wSubnet").value = w.subnet || ""; $("wDns1").value = w.dns1 || ""; $("wDns2").value = w.dns2 || "";
  } catch(e) {}
}
async function saveWifi() {
  $("wMsg").textContent = "تم الحفظ؛ بدأ الاتصال في الخلفية (مهلة 20 ثانية مع إعادة محاولة تلقائية). نقطة الوصول AP ستبقى متاحة."; $("wMsg").className = "msg";
  try {
    await api("/api/wifi", "POST", {
      ssid: $("wSsid").value.trim(), password: $("wPass").value,
      enabled: true, autoConnect: swVal("wAuto"), useStaticIP: swVal("wStatic"),
      ipAddress: $("wIp").value.trim(), gateway: $("wGw").value.trim(), subnet: $("wSubnet").value.trim(),
      dns1: $("wDns1").value.trim(), dns2: $("wDns2").value.trim()
    });
    $("wMsg").textContent = "حُفظت البيانات وبدأت محاولة الاتصال دون حجب الخادم؛ تابع الحالة أدناه. لا يعني ذلك تأكيد الاتصال بعد.";
    $("wMsg").className = "msg ok";
    setTimeout(loadWifi, 1000);
  } catch(e) { $("wMsg").textContent = e.message; $("wMsg").className = "msg err"; }
}
async function retryWifiConnection() {
  $("wMsg").textContent = "بدأت إعادة المحاولة؛ جارٍ انتظار تحديث الحالة..."; $("wMsg").className = "msg";
  try {
    await api("/api/wifi/retry", "POST", {});
    $("wMsg").textContent = "بدأت محاولة الاتصال الآن؛ هذه ليست دلالة على نجاح الاتصال."; $("wMsg").className = "msg ok";
    setTimeout(loadWifi, 1000);
  } catch(e) { $("wMsg").textContent = e.message; $("wMsg").className = "msg err"; }
}

/* Security / Advanced */
async function loadSecurity() {
  try { const d = await api("/api/settings"); setSw("secAuth", d.enableAuthentication !== false); } catch(e) {}
}
async function saveSecurity() {
  try {
    await api("/api/settings", "PUT", { enableAuthentication: swVal("secAuth") });
    $("secMsg").textContent = "تم حفظ إعدادات الأمان"; $("secMsg").className = "msg ok";
  } catch(e) { $("secMsg").textContent = e.message; $("secMsg").className = "msg err"; }
}
async function loadSystemInfo() {
  try {
    const d = await api("/api/system");
    $("sysInfo").textContent = JSON.stringify(d, null, 2);
    const s = await api("/api/settings").catch(() => null);
    if (s) setSw("advDebug", s.debugMode);
  } catch(e) { $("sysInfo").textContent = e.message; }
}
async function saveAdvanced() {
  try { await api("/api/settings", "PUT", { debugMode: swVal("advDebug") }); $("advMsg").textContent = "تم الحفظ"; $("advMsg").className = "msg ok"; }
  catch(e) { $("advMsg").textContent = e.message; $("advMsg").className = "msg err"; }
}
async function factoryReset() {
  if (!confirm("سيتم حذف كل الإعدادات والمزودات والخوادم وإعادة تشغيل الجهاز. متأكد؟")) return;
  try {
    await api("/api/factory-reset", "POST", {});
    $("advMsg").textContent = "تمت إعادة التعيين — الجهاز يعيد التشغيل...";
    setTimeout(() => location.reload(), 3000);
  } catch(e) { $("advMsg").textContent = e.message; }
}
async function rebootDevice() {
  if (!confirm("إعادة تشغيل TOKML AI SMART؟")) return;
  try { await api("/api/reboot", "POST", {}); } catch(e) {}
  setTimeout(() => location.reload(), 4000);
}

/* WebSocket */
function connectWebSocket() {
  if (ws) { try { ws.close(); } catch(e) {} }
  const proto = location.protocol === "https:" ? "wss://" : "ws://";
  try { ws = new WebSocket(proto + location.hostname + ":81/"); } catch(e) { return; }
  ws.onopen = () => ws.send(JSON.stringify({ action: "auth", username: AUTH_USER, password: AUTH_PASS }));
  ws.onmessage = ev => {
    try {
      const d = JSON.parse(ev.data);
      if (d.type === "authenticated") { wsReady = !!d.success; if (wsReady) addLog("sys", "WebSocket متصل وموثّق"); }
      if (d.type === "status") {
        $("stWifi").textContent = d.wifi ? "متصل" : "غير متصل";
        $("stHeap").textContent = Math.round((d.freeHeap || 0) / 1024) + " KB";
        $("stPresence").textContent = d.presence ? "موجود" : "غير موجود";
        if (d.recording) setReady("يسجل الآن...", false);
        else if (!listening) setReady("جاهز للاستماع", true);
        $("robotFace").classList.toggle("speaking", !!d.playing);
      }
    } catch(e) {}
  };
  ws.onclose = () => { wsReady = false; setTimeout(connectWebSocket, 5000); };
}

/* init */
$("userInput").value = AUTH_USER;
$("passInput").value = AUTH_PASS;
if (speechSynthesis && speechSynthesis.getVoices) speechSynthesis.getVoices();
$("topPill").innerHTML = "IP: <b>" + esc(location.hostname) + "</b>";

/* v3.1 interactive preview behaviors */
let liveVoice = 'Kore', liveTimer = null;
function pickLiveVoice(el){document.querySelectorAll('#liveVoices .voicecard').forEach(x=>x.classList.remove('sel'));el.classList.add('sel');liveVoice=el.dataset.v;}
async function startLivePreview(){if(!swVal('liveConsent')){$('liveMsg').textContent='يجب تفعيل الموافقة لهذه المكالمة أولاً';$('liveMsg').className='msg err';return;}try{const d=await api('/api/live/session','POST',{});if(!d.success){throw new Error(d.error||'فشل بدء جلسة Live');}for(let i=0;i<10;i++){await new Promise(r=>setTimeout(r,500));const s=await api('/api/live/status');if(s.connected){$('liveState').textContent='Listening — متصل فعليًا';$('liveDot').style.background='var(--green)';$('liveRobot').className='robot listening';$('liveMsg').textContent='اتصال Gemini Live الحقيقي نشط بصوت '+liveVoice+' عبر Backend Proxy.';$('liveMsg').className='msg ok';clearInterval(liveTimer);liveTimer=setInterval(()=>{$('liveMeter').style.width='18%';},220);return;}if(s.error)throw new Error(s.error);}throw new Error('انتهت مهلة الاتصال');}catch(e){$('liveState').textContent='غير متصل';$('liveDot').style.background='var(--red)';$('liveRobot').className='robot';$('liveMeter').style.width='0%';$('liveMsg').textContent='لم ينشأ اتصال حقيقي: '+e.message;$('liveMsg').className='msg err';}}
function endLivePreview(){clearInterval(liveTimer);$('liveState').textContent='جاهز للمكالمة';$('liveDot').style.background='var(--green)';$('liveRobot').className='robot';$('liveMeter').style.width='0%';}
function previewRobotState(state){const r=$('robotFace');if(!r)return;r.className='robot '+state;const names={listening:'أستمع إليك...',thinking:'أفكر...',happy:'سعيد',sleeping:'نائم'};setReady(names[state]||state,state!=='sleeping');}
$('sleepTimeout')?.addEventListener('change',()=>{$('sleepCustom').style.display=$('sleepTimeout').value==='custom'?'block':'none';});
function saveSleepPreview(){const v=$('sleepTimeout').value==='custom'?parseInt($('sleepCustom').value||30)*1000:parseInt($('sleepTimeout').value);api('/api/settings','PUT',{enableSleepMode:swVal('sleepEnabled'),personality:{wakeWord:$('wakeWord').value},audio:{sleepTimeout:v,vadThreshold:parseInt($('vadSensitivity').value)}}).then(()=>{$('sleepMsg').textContent='تم حفظ إعدادات النوم والاستيقاظ تجريبيًا';$('sleepMsg').className='msg ok';}).catch(e=>{$('sleepMsg').textContent=e.message;$('sleepMsg').className='msg err';});}
async function selectRoom(el){document.querySelectorAll('#roomGrid .room').forEach(x=>x.classList.remove('sel'));el.classList.add('sel');try{const d=await api('/api/servers/check','POST',{});$('deviceList').innerHTML=d.success?'<div class="device"><span>خادم المنزل الذكي</span><span class="dstate">● متصل فعليًا</span></div>':'<div class="device off"><span>خادم المنزل الذكي</span><span class="dstate">● غير متصل أو غير مُعد</span></div>';}catch(e){$('deviceList').innerHTML='<div class="device off"><span>حالة الأجهزة غير متاحة</span><span class="dstate">● غير متصل</span></div>';}}
</script>
<script>
/* Production firmware: use the real ESP32 API. Do not override window.fetch here. */
</script>





</body>
</html>
)rawliteral";


// ============================================================
// END OF PART 5/6
// ============================================================


// ============================================================
// TOKML AI SMART - PART 6/6
// Global Objects + Setup + Main Loop + Integration
// ESP32-WROOM-32 / 4MB Flash / No PSRAM
// ============================================================


// ------------------------------------------------------------
// GLOBAL OBJECTS
// ------------------------------------------------------------

StorageManager storage;

WifiManager wifiMgr;
DisplayManager displayMgr;

AudioManager audioMgr;
SensorManager sensorMgr;

LiveAiManager liveAi;
ChatManager chatMgr;
HomeManager homeMgr;

WebServerMgr webServer;

DeviceSettings deviceSettings;
SystemStatus systemStatus;
SensorData sensorData;

uint32_t bootCount = 0;


// ------------------------------------------------------------
// GLOBAL STATE
// ------------------------------------------------------------

static unsigned long lastSystemUpdate = 0;
static unsigned long lastDisplayUpdate = 0;
static bool previousTouchState = false;
static bool previousBootButtonState = HIGH;

static bool firmwareReady = false;


static const unsigned long IDLE_TIMEOUT = 20000;


// ------------------------------------------------------------
// LED CONTROL
// ------------------------------------------------------------

void setStatusLed(bool enabled) {
    digitalWrite(STATUS_LED_PIN, enabled ? HIGH : LOW);
}

// ------------------------------------------------------------
// LOAD PERSISTENT CONFIGURATION
// ------------------------------------------------------------

bool loadFirmwareConfiguration() {

    Serial.println("[TOKML] Loading configuration...");

    if (!storage.loadSettings(deviceSettings)) {
        Serial.println("[TOKML] No saved settings. Using defaults.");
    }

    std::vector<ChatProvider> chatProviders;
    std::vector<LiveProvider> liveProviders;
    std::vector<HomeServer> servers;
    std::vector<WakeWordConfig> wakeWords;

    storage.loadChatProviders(chatProviders);
    storage.loadLiveProviders(liveProviders);
    storage.loadServers(servers);
    storage.loadWakeWords(wakeWords);

    chatMgr.setProviders(chatProviders);
    liveAi.setProviders(liveProviders);
    homeMgr.setServers(servers);

    Serial.printf(
        "[TOKML] Chat providers: %u\n",
        (unsigned int)chatProviders.size()
    );

    Serial.printf(
        "[TOKML] Live providers: %u\n",
        (unsigned int)liveProviders.size()
    );

    Serial.printf(
        "[TOKML] Home servers: %u\n",
        (unsigned int)servers.size()
    );

    Serial.printf(
        "[TOKML] Wake words: %u\n",
        (unsigned int)wakeWords.size()
    );

    return true;
}


// ------------------------------------------------------------
// INITIALIZE HARDWARE
// ------------------------------------------------------------

bool initializeHardware() {

    Serial.println("[TOKML] Initializing hardware...");

    pinMode(STATUS_LED_PIN, OUTPUT);
    pinMode(TOUCH_PIN, INPUT);
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

    setStatusLed(false);

    // OLED
    if (!displayMgr.begin()) {
        Serial.println("[TOKML] Display initialization warning.");
    }

    // Audio
    if (!audioMgr.begin()) {
        Serial.println("[TOKML] Audio initialization warning.");
    }

    // Radar sensor
    if (!sensorMgr.begin()) {
        Serial.println("[TOKML] Radar initialization warning.");
    }

    return true;
}


// ------------------------------------------------------------
// INITIALIZE AI MANAGERS
// ------------------------------------------------------------

void initializeAiManagers() {

    Serial.println("[TOKML] Initializing AI managers...");

    liveAi.begin();
    chatMgr.begin();
    homeMgr.begin();
}


// ------------------------------------------------------------
// INITIALIZE NETWORK AND WEB SERVER
// ------------------------------------------------------------

bool initializeNetwork() {

    Serial.println("[TOKML] Initializing WiFi...");

    wifiMgr.begin(deviceSettings.wifi);

    Serial.println("[TOKML] Starting web services...");

    bool result = webServer.begin(
        storage,
        wifiMgr,
        displayMgr,
        audioMgr,
        sensorMgr,
        liveAi,
        chatMgr,
        homeMgr,
        deviceSettings,
        systemStatus,
        sensorData
    );

    if (!result) {
        Serial.println("[TOKML] Web server initialization failed.");
        return false;
    }

    return true;
}


// ------------------------------------------------------------
// UPDATE SENSOR INFORMATION
// ------------------------------------------------------------

void updateSystemSensors() {

    sensorMgr.loop();

    // Keep the global SensorData (used by DisplayManager and the web
    // broadcast) in sync - it was never updated in the original code,
    // so the display/UI always showed an empty sensor state.
    sensorData = sensorMgr.getData();
}


// ------------------------------------------------------------
// UPDATE SYSTEM STATUS
// ------------------------------------------------------------

void updateSystemStatus() {

    unsigned long now = millis();

    if (now - lastSystemUpdate < SYSTEM_UPDATE_INTERVAL) {
        return;
    }

    lastSystemUpdate = now;

    systemStatus.uptime = now / 1000;
    systemStatus.freeHeap = ESP.getFreeHeap();

    systemStatus.wifiConnected = wifiMgr.isConnected();

    systemStatus.audioState = audioMgr.isRecording()
        ? AUDIO_RECORDING
        : (audioMgr.isPlaying()
            ? AUDIO_PLAYING
            : AUDIO_STOPPED);

    systemStatus.wifiRSSI = wifiMgr.getRSSI();

    systemStatus.state = displayMgr.getState();
    systemStatus.wifiState = wifiMgr.getState();
    systemStatus.internetAvailable = wifiMgr.isInternetConnected();
    systemStatus.microphoneReady = audioMgr.isMicrophoneReady();
    systemStatus.speakerReady = audioMgr.isSpeakerReady();
    systemStatus.displayReady = displayMgr.isReady();
    systemStatus.radarReady = sensorData.radarConnected;
    systemStatus.filesystemReady = storage.isReady();
}
// ------------------------------------------------------------
// TOUCH HANDLING
// ------------------------------------------------------------

void handleTouchInput() {

    bool currentTouchState = digitalRead(TOUCH_PIN);

    if (currentTouchState && !previousTouchState) {

        lastTouchActivity = millis();

        Serial.println("[TOKML] Touch detected.");

        // Wake the robot when touched.  Wake-word audio detection is kept
        // separate and must not be claimed until a real detector is wired.
        displayMgr.setState(STATE_IDLE);

        setStatusLed(true);
    }

    previousTouchState = currentTouchState;
}


// ------------------------------------------------------------
// BOOT BUTTON HANDLING
// ------------------------------------------------------------

void handleBootButton() {

    static bool lastRawState = HIGH;
    static bool stableButtonState = HIGH;
    static unsigned long lastDebounceTime = 0;

    const unsigned long debounceDelay = 50;

    bool currentButtonState = digitalRead(BOOT_BUTTON_PIN);

    if (currentButtonState != lastRawState) {
        lastDebounceTime = millis();
        lastRawState = currentButtonState;
    }

    if (millis() - lastDebounceTime >= debounceDelay) {

        if (currentButtonState != stableButtonState) {

            stableButtonState = currentButtonState;

            if (stableButtonState == LOW) {

                Serial.println("[TOKML] BOOT button pressed.");

                lastTouchActivity = millis();

                displayMgr.setState(STATE_IDLE);

                setStatusLed(true);
            }
        }
    }
}

// ------------------------------------------------------------
// DISPLAY UPDATE
// ------------------------------------------------------------

void updateDisplay() {

    unsigned long now = millis();

    if (now - lastDisplayUpdate < DISPLAY_UPDATE_INTERVAL) {
        return;
    }

    lastDisplayUpdate = now;

    if (!firmwareReady) {
        displayMgr.showMessage("TOKML AI - Starting...");
        return;
    }

    if (!wifiMgr.isConnected()) {
        displayMgr.showMessage("TOKML AI - WiFi Disconnected");
        return;
    }

    displayMgr.setAIMode(deviceSettings.aiMode);
    displayMgr.showStatus(systemStatus, sensorData);
}

// ------------------------------------------------------------
// IDLE MANAGEMENT
// ------------------------------------------------------------

void updateIdleState() {

    if (!deviceSettings.enableSleepMode) {
        return;
    }

    uint32_t timeout = deviceSettings.audio.sleepTimeout;

    // Protect against an invalid/zero value saved by an older firmware.
    if (timeout < 30000UL) {
        timeout = 30000UL;
    }

    if (
        displayMgr.getState() != STATE_SLEEPING &&
        millis() - lastTouchActivity > timeout
    ) {

        displayMgr.setState(STATE_SLEEPING);

        Serial.println("[TOKML] Entering sleep state after inactivity.");

        setStatusLed(false);
    }
}


// ------------------------------------------------------------
// WIFI MONITOR
// ------------------------------------------------------------

void monitorWifi() {

    static bool previousWifiState = false;

    bool connected = wifiMgr.isConnected();

    if (connected != previousWifiState) {

        previousWifiState = connected;

        if (connected) {

            Serial.println("[TOKML] WiFi connected.");

            Serial.print("[TOKML] IP: ");
            Serial.println(wifiMgr.getLocalIP());

            displayMgr.showMessage(
                "WiFi Connected: " + wifiMgr.getLocalIP()

            );

        }
        else {

            Serial.println("[TOKML] WiFi disconnected.");

           displayMgr.showMessage("WiFi - Disconnected");

            
        }
    }
}


// ------------------------------------------------------------
// SETUP
// ------------------------------------------------------------

void setup() {

    Serial.begin(115200);

    delay(300);

    Serial.println();
    Serial.println("======================================");
    Serial.println("       TOKML AI SMART FIRMWARE");
    Serial.println("              VERSION 3.0.2");
    Serial.println("======================================");

    // 1. Initialize storage
    if (!storage.begin()) {

        Serial.println("[TOKML] Storage initialization failed.");

    }

    // 2. Boot counter
    bootCount = storage.bumpBootCount();

    Serial.printf(
        "[TOKML] Boot count: %lu\n",
        (unsigned long)bootCount
    );

    // 3. Load saved configuration
    loadFirmwareConfiguration();

    // 4. Initialize hardware
    initializeHardware();

    // 5. Initialize AI managers
    initializeAiManagers();

    // 6. Initialize WiFi and web server
    if (!initializeNetwork()) {

        Serial.println("[TOKML] Network startup warning.");

    }

    // 7. Initial states
    lastTouchActivity = millis();

    displayMgr.setAIMode(deviceSettings.aiMode);
    displayMgr.setState(STATE_IDLE);

    displayMgr.showMessage("TOKML AI - Firmware Ready");
    

    setStatusLed(true);

    firmwareReady = true;

    Serial.println();
    Serial.println("======================================");
    Serial.println("[TOKML] FIRMWARE INITIALIZATION DONE");
    Serial.println("======================================");

    Serial.print("[TOKML] Free heap: ");
    Serial.println(ESP.getFreeHeap());

    Serial.print("[TOKML] Flash size: ");
    Serial.println(ESP.getFlashChipSize());

    Serial.print("[TOKML] Boot count: ");
    Serial.println(bootCount);

    Serial.println("======================================");
}


// ------------------------------------------------------------
// MAIN LOOP
// ------------------------------------------------------------

void loop() {

    // 1. Network management
    wifiMgr.loop();

    // 2. Sensor management
    updateSystemSensors();

    // 3. Audio management
    audioMgr.loop();

    // 4. AI management
    liveAi.loop();
    chatMgr.loop();
    homeMgr.loop();

    // 5. Web server and WebSocket
    webServer.loop();

    // 6. Hardware input
    handleTouchInput();
    handleBootButton();

    // 7. WiFi monitoring
    monitorWifi();

    // 8. System monitoring
    updateSystemStatus();

    // 9. Display
    updateDisplay();

    // 10. Idle management
    updateIdleState();

    delay(2);
}


// ============================================================
// END OF TOKML AI SMART FIRMWARE
// VERSION 3.0.2
// ============================================================