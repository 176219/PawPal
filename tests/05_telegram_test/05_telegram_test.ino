/*
 * PawPal — Test 05: Wi-Fi & Telegram Bot Test
 * Board: ESP32 DevKit V1
 * Libraries required:
 *   - UniversalTelegramBot (by Brian Lough)
 *   - ArduinoJson (by Benoit Blanchon)
 *
 * Fill in your Wi-Fi credentials, Bot Token (from @BotFather), and Chat ID (from @userinfobot).
 * After uploading, your bot will message you on Telegram.
 * Try sending /ping or /status to the bot!
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>

// ====== FILL THESE IN ======
const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* BOT_TOKEN     = "YOUR_BOT_TOKEN_FROM_BOTFATHER";
const char* CHAT_ID       = "YOUR_TELEGRAM_CHAT_ID";
// ===========================

WiFiClientSecure securedClient;
UniversalTelegramBot bot(BOT_TOKEN, securedClient);

unsigned long lastCheckMs = 0;
const unsigned long CHECK_INTERVAL_MS = 1500;

void handleNewMessages(int numNewMessages) {
  for (int i = 0; i < numNewMessages; i++) {
    String chatId = String(bot.messages[i].chat_id);
    String text   = bot.messages[i].text;
    String from   = bot.messages[i].from_name;

    Serial.println("Received from " + from + " (" + chatId + "): " + text);

    if (chatId != CHAT_ID) {
      bot.sendMessage(chatId, "Unauthorized user.", "");
      continue;
    }

    if (text == "/ping") {
      bot.sendMessage(chatId, "Pong! PawPal ESP32 is online.", "");
    } else if (text == "/status") {
      String msg = "PawPal Test Status:\n";
      msg += "Wi-Fi RSSI: " + String(WiFi.RSSI()) + " dBm\n";
      msg += "Uptime: " + String(millis() / 1000) + " s";
      bot.sendMessage(chatId, msg, "");
    } else {
      bot.sendMessage(chatId, "Try /ping or /status", "");
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== PawPal Test 05: Telegram Bot ===");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected! IP: " + WiFi.localIP().toString());

  // Use Telegram's root certificate (or setInsecure() for quick testing)
  securedClient.setCACert(TELEGRAM_CERTIFICATE_ROOT);

  Serial.println("Sending startup message to Telegram...");
  if (bot.sendMessage(CHAT_ID, "PawPal is online! Send /ping or /status to test.", "")) {
    Serial.println("Message sent successfully!");
  } else {
    Serial.println("Failed to send message. Double-check BOT_TOKEN, CHAT_ID, and that you pressed Start on your bot.");
  }
}

void loop() {
  if (millis() - lastCheckMs > CHECK_INTERVAL_MS) {
    int numNew = bot.getUpdates(bot.last_message_received + 1);
    while (numNew) {
      handleNewMessages(numNew);
      numNew = bot.getUpdates(bot.last_message_received + 1);
    }
    lastCheckMs = millis();
  }
}
