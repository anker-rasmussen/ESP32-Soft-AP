#include <Arduino.h>
#include <WiFi.h>
#include <SPIFFS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <DNSServer.h>
#include <esp_wifi.h> 

// Pre-reading on the fundamentals of captive portals: https://textslashplain.com/2022/06/24/captive-portals/

// --- WiFi Config ---
// The SSID can't have a space
const char *ssid = "joinme:)"; 
const char *password = NULL;   
const int MAX_CLIENTS = 8;    
const int WIFI_CHANNEL = 6;

// --- Network Config ---
const IPAddress localIP(4, 3, 2, 1);       
const IPAddress gatewayIP(4, 3, 2, 1);     
const IPAddress subnetMask(255, 255, 255, 0);
const String localIPURL = "http://4.3.2.1"; 

// --- DNS Server Config ---
const byte DNS_PORT = 53;
DNSServer dnsServer;

// --- Web Server ---
AsyncWebServer server(80);

/**
 * @brief Sets up and starts the DNS server.
 * The DNS server is responsible for redirecting all domain name requests
 * to the ESP32's IP address.
 */
void setUpDNSServer() {
  Serial.println("Starting DNS server...");
  dnsServer.start(DNS_PORT, "*", localIP);
}

/**
 * @brief Sets up and starts the WiFi in Access Point mode.
 * It also applies a workaround for Android connectivity issues.
 */
void startSoftAccessPoint() {
  Serial.println("Setting up soft access point...");
  WiFi.mode(WIFI_MODE_AP);
  WiFi.softAPConfig(localIP, gatewayIP, subnetMask);
  WiFi.softAP(ssid, password, WIFI_CHANNEL, 0, MAX_CLIENTS);

  // Android Workaround: Disable AMPDU RX
  // This helps prevent connection issues with some Android devices.
  esp_wifi_stop();
  esp_wifi_deinit();
  wifi_init_config_t my_config = WIFI_INIT_CONFIG_DEFAULT();
  my_config.ampdu_rx_enable = false;
  esp_wifi_init(&my_config);
  esp_wifi_start();
  vTaskDelay(100 / portTICK_PERIOD_MS); 
  
  Serial.print("AP IP address: ");
  Serial.println(WiFi.softAPIP());
}

/**
 * @brief Sets up the web server routes.
 * This includes handlers for captive portal detection, serving static
 * files from SPIFFS, and a catch-all for redirecting clients.
 */
void setUpWebserver() {
  // --- Captive Portal Detection Handlers ---
  // These are essential for different OS to recognize the captive portal.
  server.on("/connecttest.txt", [](AsyncWebServerRequest *request) { request->redirect("http://logout.net"); }); // Windows 11
  server.on("/ncsi.txt", [](AsyncWebServerRequest *request) { request->redirect(localIPURL); }); // Windows 10
  server.on("/generate_204", [](AsyncWebServerRequest *request) { request->redirect(localIPURL); }); // Android
  server.on("/hotspot-detect.html", [](AsyncWebServerRequest *request) { request->redirect(localIPURL); }); // Apple
  server.on("/redirect", [](AsyncWebServerRequest *request) { request->redirect(localIPURL); }); // Microsoft
  server.on("/canonical.html", [](AsyncWebServerRequest *request) { request->redirect(localIPURL); }); // Firefox
  server.on("/success.txt", [](AsyncWebServerRequest *request) { request->send(200); }); // Firefox

  // --- Background Noise Handlers ---
  // These prevent constant requests for files that don't exist.
  server.on("/wpad.dat", [](AsyncWebServerRequest *request) { request->send(404); });
  server.on("/favicon.ico", [](AsyncWebServerRequest *request) { request->send(404); });

  // --- Serve all files from the SPIFFS `data` directory ---
  // This one line serves your index.html, style.css, logo.svg, etc.
  server.serveStatic("/", SPIFFS, "/").setDefaultFile("index.html");

  // --- Catch-All ---
  // This is the core of the captive portal. If a user requests any other
  // URL, they will be redirected to the portal page.
  server.onNotFound([](AsyncWebServerRequest *request) {
    Serial.printf("NOT FOUND: http://%s%s -> Redirecting\n", request->host().c_str(), request->url().c_str());
    request->redirect(localIPURL);
  });
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n\nCaptive Portal Starting...");

  // Initialize SPIFFS
  if(!SPIFFS.begin(true)){
    Serial.println("An Error has occurred while mounting SPIFFS");
    return;
  }

  startSoftAccessPoint();
  setUpDNSServer();
  setUpWebserver();
  
  server.begin();
  Serial.println("HTTP server started.");
  Serial.print("Startup Time: ");
  Serial.println(millis());
}

void loop() {
  dnsServer.processNextRequest();
}
