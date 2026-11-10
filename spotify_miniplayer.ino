// Spotify Mini-Player for CYD (ESP32-2432S028R)
// Shows currently playing track, album art, progress bar
// Touch controls: left = previous, center = play/pause, right = next

#include <WiFi.h>
#include <WiFiManager.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include <XPT2046_Touchscreen.h>
#include <SPI.h>



const char* SPOTIFY_CLIENT_ID     = "";
const char* SPOTIFY_CLIENT_SECRET = "";
const char* SPOTIFY_REFRESH_TOKEN = "";
// ------------------------------------------------

TFT_eSPI tft = TFT_eSPI();

// Touch pins for CYD (separate SPI bus from display)
#define XPT2046_IRQ 36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK 25
#define XPT2046_CS 33
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);

String accessToken = "";
unsigned long tokenExpiryMillis = 0;

String lastTrackId = "";
unsigned long lastPollMillis = 0;
const unsigned long POLL_INTERVAL_MS = 3000;

int trackProgressMs = 0;
int trackDurationMs = 0;
bool isPlaying = false;
unsigned long lastProgressUpdateMillis = 0;

// ---------- JPEG draw callback for TJpg_Decoder ----------
bool tftOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  if (y >= tft.height()) return 0;
  tft.pushImage(x, y, w, h, bitmap);
  return 1;
}

void setup() {
  Serial.begin(115200);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.println("Connecting WiFi...");

  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);

  TJpgDec.setJpgScale(1);
  TJpgDec.setSwapBytes(true);
  TJpgDec.setCallback(tftOutput);

  WiFiManager wm;
  // If it can't connect to a known network, it opens a hotspot named
  // "SpotifyMiniPlayer" -- connect to it from your phone, a setup page
  // will pop up automatically where you pick your WiFi and enter the password.
  bool connected = wm.autoConnect("SpotifyMiniPlayer");

  if (!connected) {
    tft.fillScreen(TFT_BLACK);
    tft.setCursor(10, 10);
    tft.println("WiFi setup failed.");
    tft.println("Restarting...");
    delay(3000);
    ESP.restart();
  }
  Serial.println("\nWiFi connected");

  tft.fillScreen(TFT_BLACK);
  tft.setCursor(10, 10);
  tft.println("Getting Spotify token...");
  refreshAccessToken();
}

void loop() {
  handleTouch();

  if (millis() - lastPollMillis > POLL_INTERVAL_MS) {
    lastPollMillis = millis();
    if (millis() > tokenExpiryMillis) {
      refreshAccessToken();
    }
    pollCurrentlyPlaying();
  }

  // Smooth-update progress bar between polls
  if (isPlaying && millis() - lastProgressUpdateMillis > 1000) {
    lastProgressUpdateMillis = millis();
    trackProgressMs += 1000;
    if (trackProgressMs > trackDurationMs) trackProgressMs = trackDurationMs;
    drawProgressBar();
  }
}

// ---------- Spotify Auth ----------
void refreshAccessToken() {
  HTTPClient http;
  http.begin("https://accounts.spotify.com/api/token");
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String authString = String(SPOTIFY_CLIENT_ID) + ":" + String(SPOTIFY_CLIENT_SECRET);
  String authEncoded = base64Encode(authString);
  http.addHeader("Authorization", "Basic " + authEncoded);

  String body = "grant_type=refresh_token&refresh_token=" + String(SPOTIFY_REFRESH_TOKEN);
  int httpCode = http.POST(body);

  if (httpCode == 200) {
    String response = http.getString();
    StaticJsonDocument<1024> doc;
    deserializeJson(doc, response);
    accessToken = doc["access_token"].as<String>();
    int expiresIn = doc["expires_in"] | 3600;
    tokenExpiryMillis = millis() + (expiresIn - 60) * 1000UL; // refresh 1 min early
    Serial.println("Token refreshed");
  } else {
    Serial.print("Token refresh failed: ");
    Serial.println(httpCode);
  }
  http.end();
}

String base64Encode(String input) {
  const char* b64chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String output = "";
  int i = 0;
  unsigned char char_array_3[3], char_array_4[4];
  int inputLen = input.length();
  const char* bytes = input.c_str();

  while (inputLen--) {
    char_array_3[i++] = *(bytes++);
    if (i == 3) {
      char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
      char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
      char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
      char_array_4[3] = char_array_3[2] & 0x3f;
      for (i = 0; i < 4; i++) output += b64chars[char_array_4[i]];
      i = 0;
    }
  }
  if (i) {
    for (int j = i; j < 3; j++) char_array_3[j] = '\0';
    char_array_4[0] = (char_array_3[0] & 0xfc) >> 2;
    char_array_4[1] = ((char_array_3[0] & 0x03) << 4) + ((char_array_3[1] & 0xf0) >> 4);
    char_array_4[2] = ((char_array_3[1] & 0x0f) << 2) + ((char_array_3[2] & 0xc0) >> 6);
    for (int j = 0; j < i + 1; j++) output += b64chars[char_array_4[j]];
    while (i++ < 3) output += '=';
  }
  return output;
}

// ---------- Poll currently playing ----------
void pollCurrentlyPlaying() {
  if (accessToken == "") return;

  HTTPClient http;
  http.begin("https://api.spotify.com/v1/me/player/currently-playing");
  http.addHeader("Authorization", "Bearer " + accessToken);
  int httpCode = http.GET();

  if (httpCode == 200) {
    String response = http.getString();
    StaticJsonDocument<4096> doc;
    DeserializationError err = deserializeJson(doc, response);
    if (err) { http.end(); return; }

    isPlaying = doc["is_playing"] | false;
    String trackId = doc["item"]["id"] | "";
    String trackName = doc["item"]["name"] | "Unknown";
    String artistName = doc["item"]["artists"][0]["name"] | "Unknown";
    trackProgressMs = doc["progress_ms"] | 0;
    trackDurationMs = doc["item"]["duration_ms"] | 1;
    lastProgressUpdateMillis = millis();

    String artUrl = doc["item"]["album"]["images"][2]["url"] | ""; // smallest image (~64x64)

    if (trackId != lastTrackId) {
      lastTrackId = trackId;
      drawTrackScreen(trackName, artistName, artUrl);
    }
    drawProgressBar();

  } else if (httpCode == 204) {
    // Nothing currently playing
    if (lastTrackId != "none") {
      lastTrackId = "none";
      tft.fillScreen(TFT_BLACK);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.setTextSize(2);
      tft.setCursor(20, 140);
      tft.println("Nothing playing");
    }
  } else {
    Serial.print("Poll failed: ");
    Serial.println(httpCode);
  }
  http.end();
}

// ---------- Drawing ----------
void drawTrackScreen(String trackName, String artistName, String artUrl) {
  tft.fillScreen(TFT_BLACK);

  // Album art (top-left area, ~100x100)
  if (artUrl != "") {
    drawAlbumArt(artUrl, 10, 10);
  }

  // Track info to the right of art
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(120, 15);
  tft.println(truncateText(trackName, 12));
  tft.setTextSize(1);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.setCursor(120, 45);
  tft.println(truncateText(artistName, 22));

  // Control zone labels (bottom row)
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(20, 210);
  tft.println("<< PREV");
  tft.setCursor(140, 210);
  tft.println("PLAY/PAUSE");
  tft.setCursor(270, 210);
  tft.println("NEXT >>");
}


void drawAlbumArt(String url, int x, int y) {
  HTTPClient http;
  http.begin(url);
  int httpCode = http.GET();
  if (httpCode == 200) {
    int len = http.getSize();
    WiFiClient* stream = http.getStreamPtr();
    uint8_t* buf = (uint8_t*)malloc(len);
    if (buf) {
      int read = 0;
      while (http.connected() && read < len) {
        size_t avail = stream->available();
        if (avail) {
          int c = stream->readBytes(buf + read, min((size_t)(len - read), avail));
          read += c;
        }
        delay(1);
      }
      TJpgDec.drawJpg(x, y, buf, len);
      free(buf);
    }
  }
  http.end();
}

void drawProgressBar() {
  int barX = 10, barY = 190, barW = 300, barH = 8;
  float pct = (float)trackProgressMs / (float)trackDurationMs;
  if (pct > 1.0) pct = 1.0;
  int fillW = (int)(barW * pct);

  tft.fillRect(barX, barY, barW, barH, TFT_DARKGREY);
  tft.fillRect(barX, barY, fillW, barH, TFT_GREEN);
}

String truncateText(String text, int maxLen) {
  if (text.length() <= maxLen) return text;
  return text.substring(0, maxLen - 2) + "..";
}

// ---------- Touch handling ----------
void handleTouch() {
  if (!ts.touched()) return;

  TS_Point p = ts.getPoint();
  // Map raw touch coords to screen coords -- may need calibration tweaks
  int x = map(p.x, 200, 3800, 0, 320);

  if (x < 100) {
    sendPlayerCommand("previous");
  } else if (x < 220) {
    sendPlayerCommand(isPlaying ? "pause" : "play");
  } else {
    sendPlayerCommand("next");
  }
  delay(400); // debounce
}

void sendPlayerCommand(String action) {
  if (accessToken == "") return;
  HTTPClient http;
  String url;
  String method = "POST";

  if (action == "previous") url = "https://api.spotify.com/v1/me/player/previous";
  else if (action == "next") url = "https://api.spotify.com/v1/me/player/next";
  else if (action == "play") { url = "https://api.spotify.com/v1/me/player/play"; method = "PUT"; }
  else if (action == "pause") { url = "https://api.spotify.com/v1/me/player/pause"; method = "PUT"; }
  else return;

  http.begin(url);
  http.addHeader("Authorization", "Bearer " + accessToken);
  http.addHeader("Content-Length", "0");

  if (method == "POST") http.POST("");
  else http.PUT("");

  http.end();

  // Force a re-poll shortly after so the UI updates fast
  lastPollMillis = millis() - POLL_INTERVAL_MS + 500;
}
