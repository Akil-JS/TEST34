#include "esp32-hal-gpio.h"
#include "DevsbotEnergyLocal.h"



#define DEBUG_devsbot  // Devsbot debug console

#ifdef DEBUG_devsbot
#define debugLogln(x) Serial.println(x)
#define debugLog(x) Serial.print(x)
#else
#define debugLog(...)
#define debugLogln(...)
#endif


TaskHandle_t sdCardTaskHandle = NULL;
TaskHandle_t dataTaskHandle=NULL;
TaskHandle_t TaskHandle_PostData_Start_S1=NULL;  // Task handle
SemaphoreHandle_t xHttpMutex=NULL;


DynamicJsonDocument  doc(1024);
SocketIOclient socketIO;
Preferences preferences;
extern readMeterData energy;
meterParams mtrparam[12];
extern sdcard card;
AsyncWebServer myserver(80);

// --- GSM Objects ---
TinyGsm modem(SerialAT);
TinyGsmClient gsmclient(modem);



void Devsbot::WiFiEvent(WiFiEvent_t event) 
{
  Serial.printf("[WiFi-event] event: %d\n", event);

  switch (event) 
    {

        //case SYSTEM_EVENT_STA_CONNECTED:
        case ARDUINO_EVENT_WIFI_STA_CONNECTED:
            Serial.println("WiFi Connected ");
            break;

        //case SYSTEM_EVENT_STA_DISCONNECTED:
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            Serial.println("WiFi disconnected");
            dBot.wifiStatus = 0;
            break;
        //case SYSTEM_EVENT_STA_LOST_IP:
        case ARDUINO_EVENT_WIFI_STA_LOST_IP:
            Serial.println("Lost IP address");
            dBot.wifiStatus = 0;
            break;
       // case SYSTEM_EVENT_STA_GOT_IP:
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            Serial.println("Got IP address");
            Serial.print("device connected : ");Serial.println(WiFi.SSID());
            dBot.wifiStatus = 1;
            break;
        case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
            Serial.println("station got conneted to ESP32");
            break;
        case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED:
            Serial.println("Station got its ip");
        case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
            Serial.println("Station got disconnected");

        default:
            break;
    }
}

void Devsbot:: begin()
{
  WiFi.onEvent(std::bind(&Devsbot::WiFiEvent, this, std::placeholders::_1));
  debugLogln("Hello i am devsbot...!\n");
  debugLogln("passing only a macid\n");
  Serial.print("MAC ID : ");Serial.println(WiFi.macAddress());

  // Initialize the SPIFFS file system
  while(!SPIFFS.begin(true)){}
  debugLogln("SPIFFS was Successfully initialized\n");

  xHttpMutex = xSemaphoreCreateMutex();
  if (xHttpMutex == NULL) 
      Serial.println("xHttpMutexFailed to create mutex");

  // Load pre-provision data if network data doesn't exist
  if((!devicePreProvisionData()) && (!SPIFFS.exists("/network_data.json")))
  {
    Serial.printf("save the ssid and password from preprovison to network file\n");
    // FIXED: Added deviceGprsApn to the arguments
    saveNetworkData(preSsid, prePassword, deviceGprsApn, String(deviceconnectivity));
  }

  EEPROMfirmwareVersion();

  // Initialize Serial1 for GSM
  SerialAT.begin(115200, SERIAL_8N1, RXD1, TXD1);

    // --- ADD THIS LINE ---
  lastGprsReconnectAttempt = 0; // Initialize GPRS reconnect timer
  // --- END OF ADDITION ---

  
  if(getNetworkDetails())
  {
    AuthToken(NULL);
  }
  else
  {
    if (!SPIFFS.exists("/network_data.json"))
      notConnetedtoNetwork=1;
    
    if (SPIFFS.exists("/meter_Address.json"))
    {
      meterAddressData();
      meterAddInSpiff=1;
    }
    return;
  }
}
// // ============================================================================
// // ADD TO: check4Gmodule() - Log signal strength after connection
// // ============================================================================
// bool Devsbot::check4Gmodule(String apn)
// {
//   Serial.println("\n[MODEM] Starting Modem Setup...");

//   if (!modem.init()) 
//   {
//     Serial.println("[MODEM] No response. Attempting to Power ON...");
//     pinMode(powerPin, OUTPUT);
//     digitalWrite(powerPin, LOW);
//     delay(100);
//     digitalWrite(powerPin, HIGH);
//     delay(1000);
//     digitalWrite(powerPin, LOW);
//     Serial.println("[MODEM] Waiting for module to boot (10s)...");
//     delay(10000);
    
//     if (!modem.restart()) 
//     {
//       Serial.println("[MODEM] Failed to initialize modem (2nd attempt). Check Hardware/Power.");
//       return false;
//     }
//   }

//   Serial.println("[MODEM] Initialized Successfully");
//   String name = modem.getModemName();
//   Serial.print("[MODEM] Name: "); Serial.println(name);
//   String info = modem.getModemInfo();
//   Serial.print("[MODEM] Info: "); Serial.println(info);

//   Serial.println("[MODEM] Waiting for network...");
//   if (!modem.waitForNetwork(30000L)) 
//   {
//     Serial.println(" fail");
//     return false;
//   }
//   Serial.println(" success");
  
//   if (modem.isNetworkConnected()) 
//   {
//     Serial.println("[MODEM] Connected to Network");
    
//     // *** NEW: Log signal strength ***
//     int signalQuality = modem.getSignalQuality();
//     Serial.print("[MODEM] Signal Quality: "); 
//     Serial.print(signalQuality);
//     Serial.print("/31 (");
    
//     // Interpretation
//     if (signalQuality >= 20) Serial.println("Excellent)");
//     else if (signalQuality >= 15) Serial.println("Good)");
//     else if (signalQuality >= 10) Serial.println("Fair)");
//     else if (signalQuality >= 5) Serial.println("Poor - May drop)");
//     else Serial.println("Very Poor - Unstable)");
    
//     // Log to server for remote monitoring
//     //deviceLog("GPRS Signal: " + String(signalQuality) + "/31");
//   }

//   Serial.print(F("[MODEM] Connecting to 4G APN: ")); Serial.print(apn);
//   if (!modem.gprsConnect(apn.c_str())) 
//   {
//     Serial.println(" failed");
//     return false;
//   }
//   Serial.println(" success");

//   if (modem.isGprsConnected()) 
//   {
//     Serial.println("[MODEM] LTE Internet connected");
//     return true;
//   }
//   else
//   {
//     Serial.println("[MODEM] No LTE Internet");
//     return false;
//   }
// }

// ============================================================================
// ENHANCED: check4Gmodule() - Robust initialization without deviceLog
// ============================================================================
// bool Devsbot::check4Gmodule(String apn)
// {
//   Serial.println("\n[MODEM] ========== Starting Modem Setup ==========");

//   // *** STEP 1: Hardware Power Cycle (if modem not responding) ***
//   if (!modem.init()) 
//   {
//     Serial.println("[MODEM] No response. Performing hardware power cycle...");
    
//     pinMode(powerPin, OUTPUT);
//     digitalWrite(powerPin, LOW);
//     delay(100);
//     digitalWrite(powerPin, HIGH);
//     delay(1000);
//     digitalWrite(powerPin, LOW);
//     Serial.println("[MODEM] Waiting for module to boot (15s)...");
//     delay(15000); // Increased from 10s to 15s for reliable boot
    
//     if (!modem.restart()) 
//     {
//       Serial.println("[MODEM] ✗ CRITICAL ERROR: Failed to initialize after power cycle");
//       Serial.println("[MODEM] → Check: Power supply (need 5V/2A minimum)");
//       Serial.println("[MODEM] → Check: Serial connections (TX/RX pins)");
//       return false;
//     }
//   }

//   Serial.println("[MODEM] Module Initialized Successfully");
//   String name = modem.getModemName();
//   Serial.print("[MODEM] Name: "); Serial.println(name);
//   String info = modem.getModemInfo();
//   Serial.print("[MODEM] Info: "); Serial.println(info);

//   // *** STEP 2: Pre-Configuration AT Commands ***
//   Serial.println("[MODEM] Applying configuration AT commands...");
  
//   // Disable echo
//   modem.sendAT(GF("E0"));
//   modem.waitResponse();
  
//   // Set verbose error reporting
//   modem.sendAT(GF("+CMEE=2"));
//   modem.waitResponse();
  
//   // Configure network mode (Automatic: 2)
//   modem.sendAT(GF("+CNMP=2"));
//   if (modem.waitResponse(10000L) != 1) {
//     Serial.println("[MODEM] Warning: Failed to set network mode");
//   }
  
//   // Set preferred mode order: LTE > WCDMA > GSM
//   modem.sendAT(GF("+CMNB=3")); 
//   modem.waitResponse();
  
//   // Enable registration URCs
//   modem.sendAT(GF("+CREG=1"));
//   modem.waitResponse();
  
//   // Check for any existing errors
//   String errorInfo = "";
//   modem.sendAT(GF("+CEER"));
//   modem.waitResponse(1000L, errorInfo);
//   Serial.print("[MODEM] Previous Error Info: "); Serial.println(errorInfo);

//   // *** STEP 3: Check SIM Card Status (WITH SAFETY FLUSH & RETRY) ***
//   Serial.println("[MODEM] Checking SIM card status...");
  
//   // 1. SAFETY FLUSH: Clear any old messages (like +CEER) from the buffer
//   while(modem.stream.available()) { modem.stream.read(); }

//   String simStatus = "";
//   // 2. RETRY LOOP: Try 5 times because SIMs take time to init after boot
//   for (int i = 0; i < 5; i++) {
//       modem.sendAT(GF("+CPIN?"));
//       if (modem.waitResponse(5000L, simStatus) == 1) {
//           if (simStatus.indexOf("READY") >= 0) break; // Success!
//           if (simStatus.indexOf("SIM PIN") >= 0 || simStatus.indexOf("SIM PUK") >= 0) break; // Locked
//       }
//       Serial.print("."); 
//       delay(1000);
//   }
//   Serial.println();
//   Serial.print("[MODEM] SIM Status: "); Serial.println(simStatus);
  
//   if (simStatus.indexOf("READY") >= 0) {
//     Serial.println("[MODEM] ✓ SIM card detected and ready");
//   } else if (simStatus.indexOf("SIM PIN") >= 0) {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: SIM card requires PIN unlock");
//     return false;
//   } else if (simStatus.indexOf("SIM PUK") >= 0) {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: SIM locked with PUK");
//     return false;
//   } else {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: SIM card not ready - " + simStatus);
//     return false;
//   }

//   // Get SIM details
//   modem.sendAT(GF("+CCID"));
//   String iccid = "";
//   if (modem.waitResponse(1000L, iccid) == 1) {
//     Serial.print("[MODEM] SIM ICCID: "); Serial.println(iccid);
//   }

//   // *** STEP 4: Wait for Network Registration ***
//   Serial.println("[MODEM] Waiting for network registration...");
//   uint8_t netAttempts = 0;
//   const uint8_t maxNetAttempts = 3;
  
//   while (netAttempts < maxNetAttempts) {
//     netAttempts++;
//     Serial.printf("[MODEM] Network registration attempt %d/%d (timeout: 60s)\n", netAttempts, maxNetAttempts);
    
//     if (modem.waitForNetwork(60000L)) { 
//       Serial.println("[MODEM] ✓ Successfully registered on network");
//       break;
//     }
    
//     if (netAttempts < maxNetAttempts) {
//       Serial.println("[MODEM] ✗ Registration failed, checking status...");
//       modem.sendAT(GF("+CREG?"));
//       String regStatus = "";
//       modem.waitResponse(1000L, regStatus);
//       Serial.print("[MODEM] Registration status: "); Serial.println(regStatus);
      
//       modem.sendAT(GF("+COPS?"));
//       String operatorInfo = "";
//       modem.waitResponse(1000L, operatorInfo);
//       Serial.print("[MODEM] Operator scan: "); Serial.println(operatorInfo);
      
//       Serial.println("[MODEM] Retrying network registration...");
//       delay(5000);
//     }
//   }
  
//   if (!modem.isNetworkConnected()) {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: Failed to register on network after all attempts");
//     return false;
//   }

//   // *** STEP 5: Check Signal Quality ***
//   int signalQuality = modem.getSignalQuality();
//   Serial.print("[MODEM] Signal Quality: "); 
//   Serial.print(signalQuality);
//   Serial.println("/31");
  
//   if (signalQuality == 0 || signalQuality == 99) {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: No cellular signal detected");
//     return false;
//   } 

//   // *** STEP 6: Connect to GPRS/Data Service ***
//   Serial.print("[MODEM] Connecting to GPRS with APN: "); Serial.println(apn);
  
//   if (modem.isGprsConnected()) {
//     Serial.println("[MODEM] Disconnecting existing GPRS session...");
//     modem.gprsDisconnect();
//     delay(2000);
//   }
  
//   // Configure APN
//   Serial.println("[MODEM] Configuring APN...");
//   modem.sendAT(GF("+CGDCONT=1,\"IP\",\""), apn, GF("\""));
//   modem.waitResponse();
  
//   // Configure DNS (Critical for A7672 SSL)
//   modem.sendAT(GF("+CDNSCFG=\"8.8.8.8\",\"8.8.4.4\""));
//   modem.waitResponse();

//   // Attempt GPRS connection
//   uint8_t gprsAttempts = 0;
//   const uint8_t maxGprsAttempts = 3;
//   bool gprsConnected = false;
  
//   while (gprsAttempts < maxGprsAttempts && !gprsConnected) {
//     gprsAttempts++;
//     Serial.printf("[MODEM] GPRS connection attempt %d/%d (timeout: 30s)\n", gprsAttempts, maxGprsAttempts);
    
//     if (modem.gprsConnect(apn.c_str())) {
//       gprsConnected = true;
//       Serial.println("[MODEM] ✓ GPRS connected successfully");
//     } else {
//       Serial.println("[MODEM] ✗ GPRS connection failed");
      
//       modem.sendAT(GF("+CEER"));
//       String errorReason = "";
//       modem.waitResponse(1000L, errorReason);
//       Serial.print("[MODEM] Error reason: "); Serial.println(errorReason);
      
//       if (gprsAttempts < maxGprsAttempts) {
//         Serial.println("[MODEM] Waiting 5s before retry...");
//         delay(5000);
//       }
//     }
//   }
  
//   if (!gprsConnected) {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: Failed to connect GPRS after all attempts");
//     return false;
//   }

//   // *** STEP 7: Verify Internet Connectivity ***
//   if (!modem.isGprsConnected()) {
//     Serial.println("[MODEM] ✗ CRITICAL ERROR: GPRS not connected after successful connect!");
//     return false;
//   }
  
//   Serial.println("[MODEM] ✓ LTE/GPRS Data connection established");
//   String ipAddress = modem.getLocalIP();
//   Serial.print("[MODEM] Assigned IP Address: "); Serial.println(ipAddress);

//   // *** STEP 8: Configure for Stable Operation ***
//   modem.sendAT(GF("+CMGF=1")); // Text mode for SMS
//   modem.waitResponse();
//   modem.sendAT(GF("+CNMI=0,0,0,0,0")); // Disable SMS URCs
//   modem.waitResponse();
  
//   // Enable TCP Keepalive to prevent network from dropping connection
//   modem.sendAT(GF("+CTCPKA=1,120,5,3")); 
//   modem.waitResponse();

//   Serial.println("[MODEM] ========== Setup Complete ==========\n");
//   return true;
// }


// ============================================================================
// ENHANCED: check4Gmodule() - Sets APN *before* registration to fix LTE Denied
// ============================================================================
bool Devsbot::check4Gmodule(String apn)
{
  Serial.println("\n[MODEM] ========== Starting Modem Setup ==========");

  // *** STEP 1: Hardware Power Cycle (if modem not responding) ***
  if (!modem.init()) 
  {
    Serial.println("[MODEM] No response. Performing hardware power cycle...");
    
    pinMode(powerPin, OUTPUT);
    digitalWrite(powerPin, LOW);
    delay(100);
    digitalWrite(powerPin, HIGH);
    delay(1000);
    digitalWrite(powerPin, LOW);
    Serial.println("[MODEM] Waiting for module to boot (15s)...");
    delay(15000); // Increased from 10s to 15s for reliable boot
    
    if (!modem.restart()) 
    {
      Serial.println("[MODEM] ✗ CRITICAL ERROR: Failed to initialize after power cycle");
      Serial.println("[MODEM] → Check: Power supply (need 5V/2A minimum)");
      Serial.println("[MODEM] → Check: Serial connections (TX/RX pins)");
      return false;
    }
  }

  Serial.println("[MODEM] Module Initialized Successfully");
  String name = modem.getModemName();
  Serial.print("[MODEM] Name: "); Serial.println(name);
  String info = modem.getModemInfo();
  Serial.print("[MODEM] Info: "); Serial.println(info);

  // *** STEP 2: Pre-Configuration AT Commands ***
  Serial.println("[MODEM] Applying configuration AT commands...");
  
  // Disable echo
  modem.sendAT(GF("E0"));
  modem.waitResponse();
  
  // Set verbose error reporting
  modem.sendAT(GF("+CMEE=2"));
  modem.waitResponse();
  
  // Configure network mode (Automatic: 2)
  modem.sendAT(GF("+CNMP=2"));
  if (modem.waitResponse(10000L) != 1) {
    Serial.println("[MODEM] Warning: Failed to set network mode");
  }
  
  // Set preferred mode order: LTE > WCDMA > GSM
  modem.sendAT(GF("+CMNB=3")); 
  modem.waitResponse();
  
  // Enable registration URCs
  modem.sendAT(GF("+CREG=1"));
  modem.sendAT(GF("+CEREG=1")); // Also enable LTE registration URCs
  modem.waitResponse();
  
  // Check for any existing errors
  String errorInfo = "";
  modem.sendAT(GF("+CEER"));
  modem.waitResponse(1000L, errorInfo);
  Serial.print("[MODEM] Previous Error Info: "); Serial.println(errorInfo);

  // *** STEP 3: Check SIM Card Status (WITH SAFETY FLUSH & RETRY) ***
  Serial.println("[MODEM] Checking SIM card status...");
  
  // 1. SAFETY FLUSH: Clear any old messages (like +CEER) from the buffer
  while(modem.stream.available()) { modem.stream.read(); }

  String simStatus = "";
  // 2. RETRY LOOP: Try 5 times because SIMs take time to init after boot
  for (int i = 0; i < 5; i++) {
      modem.sendAT(GF("+CPIN?"));
      if (modem.waitResponse(5000L, simStatus) == 1) {
          if (simStatus.indexOf("READY") >= 0) break; // Success!
          if (simStatus.indexOf("SIM PIN") >= 0 || simStatus.indexOf("SIM PUK") >= 0) break; // Locked
      }
      Serial.print("."); 
      delay(1000);
  }
  Serial.println();
  Serial.print("[MODEM] SIM Status: "); Serial.println(simStatus);
  
  if (simStatus.indexOf("READY") >= 0) {
    Serial.println("[MODEM] ✓ SIM card detected and ready");
  } else if (simStatus.indexOf("SIM PIN") >= 0) {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: SIM card requires PIN unlock");
    return false;
  } else if (simStatus.indexOf("SIM PUK") >= 0) {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: SIM locked with PUK");
    return false;
  } else {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: SIM card not ready - " + simStatus);
    return false;
  }

  // Get SIM details
  modem.sendAT(GF("+CCID"));
  String iccid = "";
  if (modem.waitResponse(1000L, iccid) == 1) {
    Serial.print("[MODEM] SIM ICCID: "); Serial.println(iccid);
  }

  // *** STEP 3.5: Configure APN (CRITICAL FIX FOR JIO/AIRTEL SWAPPING) ***
  // We must set the correct APN (or clear the old one) *before* the modem tries 
  // to attach to the LTE network. Otherwise, the network may reject the attach 
  // request because of a mismatched APN from the previous session.
  Serial.println("[MODEM] Configuring APN (Pre-Registration)...");
  Serial.print("Setting APN to: "); Serial.println(apn.length() > 0 ? apn : "[BLANK - Auto]");
  modem.sendAT(GF("+CGDCONT=1,\"IP\",\""), apn, GF("\""));
  modem.waitResponse();

  // *** STEP 4: Wait for Network Registration ***
  Serial.println("[MODEM] Waiting for network registration...");
  uint8_t netAttempts = 0;
  const uint8_t maxNetAttempts = 3;
  
  while (netAttempts < maxNetAttempts) {
    netAttempts++;
    Serial.printf("[MODEM] Network registration attempt %d/%d (timeout: 60s)\n", netAttempts, maxNetAttempts);
    
    if (modem.waitForNetwork(60000L)) { 
      Serial.println("[MODEM] ✓ Successfully registered on network");
      break;
    }
    
    if (netAttempts < maxNetAttempts) {
      Serial.println("[MODEM] ✗ Registration failed, checking status...");
      modem.sendAT(GF("+CREG?"));
      String regStatus = "";
      modem.waitResponse(1000L, regStatus);
      Serial.print("[MODEM] GSM Registration status: "); Serial.println(regStatus);

      modem.sendAT(GF("+CEREG?"));
      String lteStatus = "";
      modem.waitResponse(1000L, lteStatus);
      Serial.print("[MODEM] LTE Registration status: "); Serial.println(lteStatus);
      
      modem.sendAT(GF("+COPS?"));
      String operatorInfo = "";
      modem.waitResponse(1000L, operatorInfo);
      Serial.print("[MODEM] Operator scan: "); Serial.println(operatorInfo);
      
      Serial.println("[MODEM] Retrying network registration...");
      delay(5000);
    }
  }
  
  if (!modem.isNetworkConnected()) {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: Failed to register on network after all attempts");
    return false;
  }

  // *** STEP 5: Check Signal Quality ***
  int signalQuality = modem.getSignalQuality();
  Serial.print("[MODEM] Signal Quality: "); 
  Serial.print(signalQuality);
  Serial.println("/31");
  
  if (signalQuality == 0 || signalQuality == 99) {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: No cellular signal detected");
    return false;
  } 

  // *** STEP 6: Connect to GPRS/Data Service ***
  Serial.print("[MODEM] Connecting to GPRS...");
  
  if (modem.isGprsConnected()) {
    Serial.println("[MODEM] Disconnecting existing GPRS session...");
    modem.gprsDisconnect();
    delay(2000);
  }
  
  // Configure DNS (Critical for A7672 SSL)
  modem.sendAT(GF("+CDNSCFG=\"8.8.8.8\",\"8.8.4.4\""));
  modem.waitResponse();

  // Attempt GPRS connection
  uint8_t gprsAttempts = 0;
  const uint8_t maxGprsAttempts = 3;
  bool gprsConnected = false;
  
  while (gprsAttempts < maxGprsAttempts && !gprsConnected) {
    gprsAttempts++;
    Serial.printf("[MODEM] GPRS connection attempt %d/%d (timeout: 30s)\n", gprsAttempts, maxGprsAttempts);
    
    if (modem.gprsConnect(apn.c_str())) {
      gprsConnected = true;
      Serial.println("[MODEM] ✓ GPRS connected successfully");
    } else {
      Serial.println("[MODEM] ✗ GPRS connection failed");
      
      modem.sendAT(GF("+CEER"));
      String errorReason = "";
      modem.waitResponse(1000L, errorReason);
      Serial.print("[MODEM] Error reason: "); Serial.println(errorReason);
      
      if (gprsAttempts < maxGprsAttempts) {
        Serial.println("[MODEM] Waiting 5s before retry...");
        delay(5000);
      }
    }
  }
  
  if (!gprsConnected) {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: Failed to connect GPRS after all attempts");
    return false;
  }

  // *** STEP 7: Verify Internet Connectivity ***
  if (!modem.isGprsConnected()) {
    Serial.println("[MODEM] ✗ CRITICAL ERROR: GPRS not connected after successful connect!");
    return false;
  }
  
  Serial.println("[MODEM] ✓ LTE/GPRS Data connection established");
  String ipAddress = modem.getLocalIP();
  Serial.print("[MODEM] Assigned IP Address: "); Serial.println(ipAddress);

  // *** STEP 8: Configure for Stable Operation ***
  modem.sendAT(GF("+CMGF=1")); // Text mode for SMS
  modem.waitResponse();
  modem.sendAT(GF("+CNMI=0,0,0,0,0")); // Disable SMS URCs
  modem.waitResponse();
  
  // Enable TCP Keepalive to prevent network from dropping connection
  modem.sendAT(GF("+CTCPKA=1,120,5,3")); 
  modem.waitResponse();

  Serial.println("[MODEM] ========== Setup Complete ==========\n");
  return true;
}



// ============================================================================
// NEW: diagnoseModemIssues() - Diagnostics without deviceLog
// ============================================================================
bool Devsbot::diagnoseModemIssues()
{
  Serial.println("\n[MODEM DIAGNOSTICS] ==================== Starting ====================");
  
  // Test 1: Basic AT communication
  Serial.println("[TEST 1] Basic AT Communication...");
  modem.sendAT("");
  if (modem.waitResponse(1000L) == 1) {
    Serial.println("  ✓ Modem responding to AT commands");
  } else {
    Serial.println("  ✗ FAIL: Modem not responding");
    return false;
  }
  
  // Test 2: SIM Card Detection
  Serial.println("[TEST 2] SIM Card Detection...");
  modem.sendAT(GF("+CPIN?"));
  String simResponse = "";
  if (modem.waitResponse(5000L, simResponse) == 1) {
    Serial.print("  SIM Status: "); Serial.println(simResponse);
    if (simResponse.indexOf("READY") >= 0) {
      Serial.println("  ✓ SIM card detected and ready");
    } else {
      Serial.println("  ✗ FAIL: SIM card issue - " + simResponse);
      return false;
    }
  } else {
    Serial.println("  ✗ FAIL: No SIM card detected");
    return false;
  }
  
  // Test 3: SIM Card Info
  Serial.println("[TEST 3] SIM Card Information...");
  modem.sendAT(GF("+CCID"));
  String iccid = "";
  if (modem.waitResponse(1000L, iccid) == 1) {
    Serial.print("  ICCID: "); Serial.println(iccid);
  }
  
  modem.sendAT(GF("+CIMI"));
  String imsi = "";
  if (modem.waitResponse(1000L, imsi) == 1) {
    Serial.print("  IMSI: "); Serial.println(imsi);
  }
  
  // Test 4: Network Registration
  Serial.println("[TEST 4] Network Registration Status...");
  modem.sendAT(GF("+CREG?"));
  String regStatus = "";
  modem.waitResponse(1000L, regStatus);
  Serial.print("  Registration: "); Serial.println(regStatus);
  
  // Check LTE Registration (Critical for Jio)
  modem.sendAT(GF("+CEREG?"));
  String lteStatus = "";
  modem.waitResponse(1000L, lteStatus);
  Serial.print("  LTE Registration (+CEREG): "); Serial.println(lteStatus);
  
  if (regStatus.indexOf(",1") >= 0 || regStatus.indexOf(",5") >= 0 || 
      lteStatus.indexOf(",1") >= 0 || lteStatus.indexOf(",5") >= 0) {
      Serial.println("  ✓ Network Registered (Home or Roaming)");
  } else if (regStatus.indexOf(",3") >= 0 || lteStatus.indexOf(",3") >= 0) {
      Serial.println("  ✗ CRITICAL: Registration DENIED. Check SIM/Plan.");
  } else {
      Serial.println("  ✗ Not Registered (Searching...)");
  }

  // Test 5: Operator Information
  Serial.println("[TEST 5] Network Operator...");
  modem.sendAT(GF("+COPS?"));
  String operatorInfo = "";
  modem.waitResponse(1000L, operatorInfo);
  Serial.print("  Operator: "); Serial.println(operatorInfo);
  
  // Test 6: Signal Quality
  Serial.println("[TEST 6] Signal Quality...");
  int signalQuality = modem.getSignalQuality();
  Serial.print("  RSSI: "); Serial.print(signalQuality); Serial.println("/31");
  
  if (signalQuality == 0 || signalQuality == 99) {
    Serial.println("  ✗ NO SIGNAL");
    return false;
  } else {
    Serial.println("  ✓ Signal Detected");
  }
  
  // Test 7: Network Technology
  Serial.println("[TEST 7] Network Technology...");
  modem.sendAT(GF("+COPS=3,2"));
  modem.waitResponse();
  modem.sendAT(GF("+COPS?"));
  String netTech = "";
  modem.waitResponse(1000L, netTech);
  Serial.print("  Network: "); Serial.println(netTech);
  
  // Test 8: APN Configuration
  Serial.println("[TEST 8] APN Configuration...");
  modem.sendAT(GF("+CGDCONT?"));
  String apnConfig = "";
  modem.waitResponse(1000L, apnConfig);
  Serial.print("  Configured APNs: "); Serial.println(apnConfig);
  
  // Test 9: PDP Context Status
  Serial.println("[TEST 9] Data Connection Status...");
  modem.sendAT(GF("+CGACT?"));
  String pdpStatus = "";
  modem.waitResponse(1000L, pdpStatus);
  Serial.print("  PDP Context: "); Serial.println(pdpStatus);
  
  // Test 10: IP Address
  if (modem.isGprsConnected()) {
    Serial.println("[TEST 10] IP Address Assignment...");
    String ipAddress = modem.getLocalIP();
    Serial.print("  Assigned IP: "); Serial.println(ipAddress);
  }
  
  Serial.println("[MODEM DIAGNOSTICS] ==================== Complete ====================\n");
  return true;
}


void Devsbot:: RWToEEPROM(const char* authToken) //perform both read and write 
{
  bool checkval;
  preferences.begin("devsbot", false);
  if(!preferences.getBool("check",0)) // writing a authtoke to EEPROM once ,if check is not there in namespcae it will return a 0 ,while opening a eeprom for a first time it will return a 0
  {
    debugLogln("writing a authtoken to a EEPROM...\n"); //put devcie log here
    preferences.putBool("check",1); // check variable make a check key value to 1 again if we open a  namespce devsbot it value set to 1
    preferences.putString("authtoken",authToken);
  }
  checkval=preferences.getBool("check",defaultCheckVal);
  devsbotAuthToken=preferences.getString("authtoken","");
  debugLog("authtoken read from RWEEPROM :  ");debugLogln(devsbotAuthToken);
  debugLog("checkval :  ");debugLogln(checkval);
  preferences.end();
}

void Devsbot:: ReadOnlyEEPROM()
{
  preferences.begin("devsbot", true);
  devsbotAuthToken=preferences.getString("authtoken","");
  debugLog("authtoken read from Read only EEPROM :  ");debugLogln(devsbotAuthToken);
  preferences.end();
}





void Devsbot ::wifiConnectionChecking(String ssid,String passwrd)
{
  WiFi.begin(ssid.c_str(),passwrd.c_str());
  Serial.printf("wifi connection cheking begin..\n");
  uint64_t wifiStartMillis = millis();
  uint64_t wifiEndMillis = wifiStartMillis + wifiWating;
  if(wifiStatus != 1)
  {
    while(wifiStartMillis <= wifiEndMillis)
    {
      wifiStartMillis = millis();
      if (wifiStatus == 1)
      {
        debugLog("Device connected to: ");debugLogln(WiFi.SSID());
        delay(100);
        //vTaskDelay(200/portTICK_PERIOD_MS);
        debugLog("device local IP : ");debugLogln(WiFi.localIP());
        if(devsbotAuthToken!="")
          deviceLog("Device connected to:  " + String(WiFi.SSID()) + "password: " + String(WiFi.psk()));
       // deviceLog("Device connected to:  " + String(WiFi.SSID()));
        break;
      }
    }
  }
  Serial.printf("wifi connection End..\n");
}



void Devsbot::EEPROMfirmwareVersion()
{
  preferences.begin("version", false); //prefernece version .
  if(!preferences.getBool("tempVal",0))
  {
    Serial.printf("put a firmVersion to EEPROM\n");
    preferences.putBool("tempVal",1);
    preferences.putFloat("firmVersion",1.0);
  }
  deviceFirmwareVersion=preferences.getFloat("firmVersion",defaultFirmwareVersion); // it will return a defaultFirmwareVersion version if there is no key of firmwareVersion
  Serial.printf("read a firmware Version from a EEPROM");
  debugLog("device Frimware version : ");debugLogln(deviceFirmwareVersion);
  preferences.end();
}

/*String Devsbot::sendHttpRequest(String endpoint,String payload, char *method) 
{
  HTTPClient httpClient;
  httpMethodTaken=1; //flag to make a http post 
  uint8_t provisionCnt=0;
  String responseString="";
  int statusCode;
 
  
  debugLog("jwtToken : ");debugLogln(jwtToken);
  while(1)
  {
    if (strcmp(method, "POST") == 0) 
    {
      debugLogln("post method");
      httpClient.begin(endpoint);
      httpClient.addHeader("Authorization", "Bearer " + jwtToken);
      httpClient.addHeader("Content-Type", "application/x-www-form-urlencoded");
      statusCode=httpClient.POST(payload);
    } 
    else 
    {
      debugLogln("GET method");
      httpClient.begin(endpoint);
      httpClient.addHeader("Authorization","Bearer " + jwtToken);
      statusCode=httpClient.GET();
    }
    responseString = httpClient.getString();
    if(statusCode!=200)
    {
      provisionCnt++;
      debugLog("response code : ");debugLogln(statusCode);
      httpClient.end();
      if(wifiStatus==0)
        return responseString;
        //reconnectingToWifi();
      
      if(provisionCnt==apiHitCnt)
      {
        debugLogln("fail to get a provision data ");
        // deviceLog("fail to get a provision data ");
        break;
      }
    }
    else if(statusCode==200)
    {
      break;
    }
    
  }
  httpClient.end();

  if(responseString!="")
  {
    httpMethodTaken=0;
    return responseString;
  }
  else
  {
    httpMethodTaken=0;
    return String(statusCode);
  }
}*/


/*String Devsbot::sendHttpRequest(String endpoint,String payload, char *method) 
{
  HTTPClient httpClient;
  httpMethodTaken=1; //flag to make a http post 
  uint8_t provisionCnt=0;
  String responseString="";
  int statusCode;
 
  
  debugLog("jwtToken : ");debugLogln(jwtToken);
  while(1)
  {
    if (strcmp(method, "POST") == 0) 
    {
      debugLogln("post method");
      httpClient.begin(endpoint);
      httpClient.addHeader("Authorization", "Bearer " + jwtToken);
      httpClient.addHeader("Content-Type", "application/x-www-form-urlencoded");
      statusCode=httpClient.POST(payload);
    } 
    else 
    {
      debugLogln("GET method");
      httpClient.begin(endpoint);
      httpClient.addHeader("Authorization","Bearer " + jwtToken);
      statusCode=httpClient.GET();
    }
    // responseString = httpClient.getString();
    if(statusCode!=200)
    {
      provisionCnt++;
      debugLog("response code : ");debugLogln(statusCode);
      httpClient.end();
      if(wifiStatus==0)
      {
        httpMethodTaken=0;
        return String(statusCode);
      }
        // break;
        //reconnectingToWifi();
      
      if(provisionCnt==apiHitCnt)
      {
        debugLogln("fail to get a provision data ");
        httpMethodTaken=0;
        return String(statusCode);
        // deviceLog("fail to get a provision data ");
        // break;
      }
    }
    else if(statusCode==200)
    {
      break;
    }
    
  }
  //httpClient.end();
if(strcmp(method, "OTA") == 0)
{
  int contentLength = httpClient.getSize();
  bool canBegin = Update.begin(contentLength);

  if (!canBegin) 
  {
    Serial.println("Not enough space to begin OTA");
    httpClient.end();
    httpMethodTaken=0;
    return "0";
  }

  WiFiClient* stream = httpClient.getStreamPtr();
  size_t written = 0;

  const int chunkSize = 1024;
  uint8_t buff[chunkSize] = {0};
  uint64_t lastDataTime=millis();

  while (httpClient.connected() && written < contentLength) 
  {
    Serial.println("inside a while of httpClient");
    size_t available = stream->available();
    Serial.print("available");Serial.println(available);
    if (available) 
    {
      size_t len = stream->readBytes(buff, ((available > sizeof(buff)) ? sizeof(buff) : available));
      Serial.print("len : ");Serial.println(len);
      size_t writtenThisChunk = Update.write(buff, len);
      Serial.print("writtenThisChunk");Serial.println(writtenThisChunk);
      if (writtenThisChunk != len) 
      {
        Serial.println("Failed to write the received chunk to flash");
        httpClient.end();
        Update.end();
        break;
      }
      written += writtenThisChunk;
      Serial.printf("Written: %u/%u bytes\n", written, contentLength);
      Serial.println();

      lastDataTime=millis();
    }
    else
    {
      if (millis() - lastDataTime > (40*1000)) 
      {
        Serial.println("Timeout: No data received from server!");
        httpClient.end();
        break;
      }
    }
    vTaskDelay(10/portTICK_PERIOD_MS); // Small delay to allow other tasks
  }

  if (Update.end(true)) 
  {
    Serial.println("OTA update completed successfully");
    if (Update.isFinished()) 
    {
      // firmwareVersionSend();
      Serial.println("Update successfully finished. need to sendFirwareVersion");
      httpClient.end();
      httpMethodTaken=0;
      return "1";
      // ESP.restart();
    } 
    else 
    {
      Serial.println("Update not finished? Something went wrong!");
      ESP.restart();
    }
  } 
  else 
  {
    Serial.printf("Error Occurred. Error #: %u\n", Update.getError());
    ESP.restart();
  }
}
else
  responseString = httpClient.getString();


  httpClient.end();
  httpMethodTaken=0;

  if(responseString!="")
    return responseString;
  else
    return String(statusCode);
}*/



// // --- UPDATED: Generic HTTP Request for WiFi and GSM ---
// String Devsbot::sendHttpRequest(Client *client, String endpoint, String payload, char *method) 
// {
//   if(xSemaphoreTake(xHttpMutex, portMAX_DELAY) == pdTRUE)
//   {
//     // Use SSLClient wrapper for HTTPS support on Generic Clients (TinyGSM or WiFi)
//     // Note: 'client' here is either &gsmclient or &wifiClient
//     SSLClient secure_layer(client);
//     secure_layer.setInsecure(); // Bypass certificate checks for simplicity

//     // Use ArduinoHttpClient
//     HttpClient httpClient = HttpClient(secure_layer, hostname, port);
    
//     uint8_t provisionCnt=0;
//     String responseString="";
//     int statusCode = 0;
//     int contentLength = 0;
    
//     debugLog("jwtToken : ");debugLogln(jwtToken);

//     while(1)
//     {
//       httpClient.beginRequest();
//       if (strcmp(method, "POST") == 0) 
//       {
//         debugLogln("post method");
//         httpClient.post(endpoint);
//         httpClient.sendHeader("Authorization", "Bearer " + jwtToken);
//         httpClient.sendHeader("Content-Type", "application/x-www-form-urlencoded");
//         httpClient.sendHeader("Content-Length", payload.length());
//         httpClient.print(payload);
//       } 
//       else 
//       {
//         debugLogln("GET method");
//         httpClient.get(endpoint);
//         httpClient.sendHeader("Authorization","Bearer " + jwtToken);
//       }
//       httpClient.endRequest();

//       statusCode = httpClient.responseStatusCode();
      
//       if(statusCode != 200)
//       {
//         provisionCnt++;
//         debugLog("response code : ");debugLogln(statusCode);
//         httpClient.stop(); // Close connection to retry
        
//         if(wifiStatus==0 && connectivityType=="0") // If WiFi lost
//         {
//            // Handle reconnection elsewhere or return generic error
//            xSemaphoreGive(xHttpMutex);
//            return String(statusCode);
//         }
        
//         if(provisionCnt >= apiHitCnt)
//         {
//           debugLogln("fail to get a provision data ");
//           xSemaphoreGive(xHttpMutex);
//           return String(statusCode);
//         }
//         delay(2000);
//       }
//       else // Success 200
//       {
//         break;
//       }
//     }

//     // Handle OTA specifically
//     if(strcmp(method, "OTA") == 0)
//     {
//         contentLength = httpClient.contentLength();
//         if (contentLength <= 0 || !Update.begin(contentLength)) {
//             Serial.println("Not enough space or invalid length for OTA");
//             httpClient.stop();
//             xSemaphoreGive(xHttpMutex);
//             return "0";
//         }

//         uint8_t buff[512];
//         int totalRead = 0;
//         while (httpClient.connected() || httpClient.available()) {
//             size_t len = httpClient.readBytes(buff, sizeof(buff));
//             if (len > 0) {
//                 Update.write(buff, len);
//                 totalRead += len;
//             } else {
//                 break;
//             }
//         }

//         if (Update.end(true)) {
//             Serial.println("OTA Update successful! Rebooting...");
//             xSemaphoreGive(xHttpMutex);
//             return "1"; 
//         } else {
//             Serial.printf("OTA Error #: %u\n", Update.getError());
//             ESP.restart();
//         }
//     }
//     else
//     {
//         responseString = httpClient.responseBody();
//     }

//     httpClient.stop();
//     xSemaphoreGive(xHttpMutex);

//     if(responseString != "")
//         return responseString;
//     else
//         return String(statusCode);
//   }
//   else
//   {
//     Serial.printf("xHttpMutex is taken ");
//     return "";
//   }
// }

// // --- UPDATED: Generic HTTP Request for WiFi and GSM ---
// String Devsbot::sendHttpRequest(Client *client, String endpoint, String payload, char *method) 
// {
//       // 1. Check GPRS/Network status BEFORE the mutex
//     if (connectivityType == "1" && !modem.isGprsConnected()) {
//         debugLogln("[HTTP] GPRS disconnected. Aborting.");
//         return "GPRS_DISCONNECTED"; // Return a custom error
//     }
//     if (connectivityType == "0" && wifiStatus == 0) {
//         debugLogln("[HTTP] WiFi disconnected. Aborting.");
//         return "WIFI_DISCONNECTED";
//     }
//     // 2. Use your 5-second timeout for the mutex
//     const TickType_t mutexTimeout = pdMS_TO_TICKS(5000); 
//   if(xSemaphoreTake(xHttpMutex, mutexTimeout) == pdTRUE)
//   {
//     // Use SSLClient wrapper for HTTPS support on Generic Clients (TinyGSM or WiFi)
//     // Note: 'client' here is either &gsmclient or &wifiClient
//     SSLClient secure_layer(client);
//     secure_layer.setInsecure(); // Bypass certificate checks for simplicity

//     // Use ArduinoHttpClient
//     HttpClient httpClient = HttpClient(secure_layer, hostname, port);
    
//     uint8_t provisionCnt=0;
//     String responseString="";
//     int statusCode = 0;
//     int contentLength = 0;
    
//     debugLog("jwtToken : ");debugLogln(jwtToken);

//     while(1)
//     {
//       httpClient.beginRequest();
//       if (strcmp(method, "POST") == 0) 
//       {
//         debugLogln("post method");
//         httpClient.post(endpoint);
//         httpClient.sendHeader("Authorization", "Bearer " + jwtToken);
//         httpClient.sendHeader("Content-Type", "application/x-www-form-urlencoded");
//         httpClient.sendHeader("Content-Length", payload.length());
//         httpClient.print(payload);
//       } 
//       else 
//       {
//         debugLogln("GET method");
//         httpClient.get(endpoint);
//         httpClient.sendHeader("Authorization","Bearer " + jwtToken);
//       }
//       httpClient.endRequest();

//       statusCode = httpClient.responseStatusCode();
      
//       if(statusCode != 200)
//       {
//         provisionCnt++;
//         debugLog("response code : ");debugLogln(statusCode);
//         httpClient.stop(); // Close connection to retry
        
//         if(wifiStatus==0 && connectivityType=="0") // If WiFi lost
//         {
//            // Handle reconnection elsewhere or return generic error
//            xSemaphoreGive(xHttpMutex);
//            return String(statusCode);
//         }
        
//         if(provisionCnt >= apiHitCnt)
//         {
//           debugLogln("fail to get a provision data ");
//           xSemaphoreGive(xHttpMutex);
//           return String(statusCode);
//         }
//         delay(2000);
//       }
//       else // Success 200
//       {
//         break;
//       }
//     }

//     // Handle OTA specifically
//     if(strcmp(method, "OTA") == 0)
//     {
//         contentLength = httpClient.contentLength();
//         if (contentLength <= 0 || !Update.begin(contentLength)) {
//             Serial.println("Not enough space or invalid length for OTA");
//             httpClient.stop();
//             xSemaphoreGive(xHttpMutex);
//             return "0";
//         }

//         uint8_t buff[512];
//         int totalRead = 0;
//         while (httpClient.connected() || httpClient.available()) {
//             size_t len = httpClient.readBytes(buff, sizeof(buff));
//             if (len > 0) {
//                 Update.write(buff, len);
//                 totalRead += len;
//             } else {
//                 break;
//             }
//         }

//         if (Update.end(true)) {
//             Serial.println("OTA Update successful! Rebooting...");
//             xSemaphoreGive(xHttpMutex);
//             return "1"; 
//         } else {
//             Serial.printf("OTA Error #: %u\n", Update.getError());
//             ESP.restart();
//         }
//     }
//     else
//     {
//         responseString = httpClient.responseBody();
//     }

//     httpClient.stop();
//     xSemaphoreGive(xHttpMutex);

//     if(responseString != "")
//         return responseString;
//     else
//         return String(statusCode);
//   }
//   else
//   {
//     Serial.printf("xHttpMutex is taken ");
//     return "";
//   }
// }

// In DevsbotEnergyLocal.cpp

// ============================================================================
// UPDATED: sendHttpRequest() - Add extra safety checks
// ============================================================================
String Devsbot::sendHttpRequest(Client *client, String endpoint, String payload, 
                                 const char *method, const char* contentType, 
                                 const char* callerName)
{
    String logHeader = "\n==============================================================================\n";
    logHeader += "[HTTP Request] Caller: [" + String(callerName) + "]\n";
    logHeader += "----------------------------------------\n";
    logHeader += "  - Method:     " + String(method) + "\n";
    logHeader += "  - Endpoint:   " + endpoint + "\n";
    if (payload.length() > 200) {
        logHeader += "  - Payload:    (Batch Data Snippet) " + payload.substring(0, 100) + "...\n";
    } else if (payload.length() > 0) {
        logHeader += "  - Payload:    " + payload + "\n";
    }
    logHeader += "----------------------------------------";
    debugLogln(logHeader);

    String responseString = "";
    const TickType_t mutexTimeout = pdMS_TO_TICKS(5000);

    if (xSemaphoreTake(xHttpMutex, mutexTimeout) == pdTRUE)
    {
        // *** ENHANCED CONNECTIVITY CHECK ***
        if (connectivityType == "0" && wifiStatus == 0) {
            debugLogln("  - Result:     ABORTED (WiFi Disconnected)");
            debugLogln("==============================================================================");
            xSemaphoreGive(xHttpMutex);
            return "WIFI_DISCONNECTED";
        }
        if (connectivityType == "1") {
            if (!modem.isGprsConnected()) {
                debugLogln("  - Result:     ABORTED (GPRS Disconnected)");
                debugLogln("==============================================================================");
                xSemaphoreGive(xHttpMutex);
                return "GPRS_DISCONNECTED";
            }
            // *** EXTRA SAFETY: Verify modem is still registered on network ***
            if (!modem.isNetworkConnected()) {
                debugLogln("  - Result:     ABORTED (Modem Network Lost)");
                debugLogln("==============================================================================");
                xSemaphoreGive(xHttpMutex);
                return "GPRS_NETWORK_LOST";
            }
        }
        if (client == nullptr) {
            debugLogln("  - Result:     ABORTED (Client is NULL)");
            debugLogln("==============================================================================");
            xSemaphoreGive(xHttpMutex);
            return "CLIENT_NULL";
        }

        httpMethodTaken = 1;
        int statusCode = 0;

        uint8_t maxAttempts = apiHitCnt;
        bool isBatchSend = (strstr(callerName, "_Batch") != NULL);
        if (isBatchSend) {
            maxAttempts = 3;
            debugLogln("  - Batch send detected, attempting only once.");
        }

        SSLClient secure_layer(client);
        secure_layer.setInsecure(); 
        HttpClient httpClient = HttpClient(secure_layer, hostname, port);
        httpClient.setTimeout(15000); // *** INCREASED from 10s to 15s for GPRS ***

        uint8_t attemptCnt = 0;
        
        // Inside the while loop where you check statusCode:
        while (attemptCnt < maxAttempts)
        {
            attemptCnt++;
            debugLogln("  - Attempt " + String(attemptCnt) + "/" + String(maxAttempts) + "...");

            // Re-check connection inside loop
            if ((connectivityType == "0" && wifiStatus == 0) || 
                (connectivityType == "1" && !modem.isGprsConnected())) {
                debugLogln("  - Result:     ABORTED (Network lost during retry)");
                statusCode = -100;
                break; 
            }

            httpClient.beginRequest();
            if (strcmp(method, "POST") == 0) {
                httpClient.post(endpoint);
                httpClient.sendHeader("Authorization", "Bearer " + jwtToken);
                httpClient.sendHeader("Content-Type", contentType);
                httpClient.sendHeader("Content-Length", payload.length());
                httpClient.print(payload);
            } else {
                httpClient.get(endpoint);
                httpClient.sendHeader("Authorization", "Bearer " + jwtToken);
            }
            httpClient.endRequest();

            statusCode = httpClient.responseStatusCode();

            // *** NEW: Detect SSL/Connection failures ***
            if (statusCode < 0 && connectivityType == "1") {
                // Negative codes = connection/SSL failures
                if (statusCode == -3 || statusCode == -1 || statusCode == -2) {
                    //extern uint8_t recentSslFailureFlag; // Declared globally
                    recentSslFailureFlag = 1;
                    Serial.printf("[SSL] ERROR CODE %d detected - SSL handshake or connection failed\n", statusCode);
                    
                    // For SSL errors, don't waste time retrying immediately
                    if (!isBatchSend && attemptCnt < maxAttempts) {
                        debugLogln("  - SSL error - waiting 5s before retry...");
                        vTaskDelay(pdMS_TO_TICKS(5000)); // Longer delay for SSL issues
                    }
                }
            }

            if (statusCode > 0) {
                responseString = httpClient.responseBody();
                if (statusCode == 200 || statusCode == 201) {
                    debugLogln("  - Result:     SUCCESS | Code: " + String(statusCode));
                    
                    // *** CLEAR SSL failure flag on success ***
                    if (connectivityType == "1") {
                        //extern uint8_t recentSslFailureFlag;
                        if (recentSslFailureFlag) {
                            recentSslFailureFlag = 0;
                            Serial.println("[SSL] Connection recovered - clearing failure flag");
                        }
                    }
                    break;
                } else {
                    debugLogln("  - Result:     FAILED | Server Error Code: " + String(statusCode));
                }
            } else {
                debugLogln("  - Result:     FAILED | HTTP Client Error Code: " + String(statusCode));
                responseString = String(statusCode);
            }

            httpClient.stop();

            if (attemptCnt >= maxAttempts) {
                debugLogln("--> Request failed after all " + String(maxAttempts) + " attempts.");
                break; 
            }
            
            if (!isBatchSend) {
                vTaskDelay(pdMS_TO_TICKS(2000)); // Normal retry delay
            }
        }

        httpClient.stop();
        httpMethodTaken = 0;
        xSemaphoreGive(xHttpMutex);
        debugLogln("==============================================================================");

        if (statusCode == 200 || statusCode == 201) {
            return responseString;
        } else {
            return String(statusCode);
        }
    }
    else
    {
        debugLogln("\n--> DEADLOCK DETECTED: HTTP mutex busy >5s! Request [" + String(callerName) + "] blocked.");
        httpMethodTaken = 0;
        return "MUTEX_TIMEOUT_DEADLOCK";
    }
}

// In DevsbotEnergyLocal.cpp

/**
 * @brief Performs an OTA update using the active client (WiFi or GPRS).
 */
String Devsbot::performOTAUpdate(Client *client, String endpoint, const char* callerName)
{
    // --- 1. Structured Logging ---
    String logHeader = "\n==============================================================================\n";
    logHeader += "[HTTP Request] Caller: [" + String(callerName) + "]\n";
    logHeader += "----------------------------------------\n";
    logHeader += "  - Method:     OTA (GET)\n";
    logHeader += "  - Endpoint:   " + endpoint + "\n";
    logHeader += "----------------------------------------";
    debugLogln(logHeader);

    // --- 2. Check for ANY connection ---
    if (connectivityType == "0" && wifiStatus == 0) {
        debugLogln("  - Result:     ABORTED (WiFi Disconnected)");
        debugLogln("==============================================================================");
        return "OTA_NO_WIFI";
    }
    if (connectivityType == "1" && !modem.isGprsConnected()) {
        debugLogln("  - Result:     ABORTED (GPRS Disconnected)");
        debugLogln("==============================================================================");
        return "OTA_NO_GPRS";
    }
    if (client == nullptr) {
        debugLogln("  - Result:     ABORTED (Client is NULL)");
        debugLogln("==============================================================================");
        return "CLIENT_NULL";
    }

    String responseString = "";
    const TickType_t mutexTimeout = pdMS_TO_TICKS(5000);

    // 3. Timed Mutex Wait
    if (xSemaphoreTake(xHttpMutex, mutexTimeout) == pdTRUE)
    {
        httpMethodTaken = 1;
        int statusCode = 0;
        
        SSLClient secure_layer(client);
        secure_layer.setInsecure(); 
        HttpClient httpClient = HttpClient(secure_layer, hostname, port);
        httpClient.setTimeout(15000); // Longer timeout for OTA start

        debugLogln("  - Attempting to start OTA download...");
        
        httpClient.beginRequest();
        httpClient.get(endpoint);
        httpClient.sendHeader("Authorization", "Bearer " + jwtToken);
        httpClient.endRequest();

        statusCode = httpClient.responseStatusCode();

        if (statusCode == 200)
        {
            int contentLength = httpClient.contentLength();
            if (contentLength <= 0) {
                debugLogln("  - Result:     FAILED | OTA Error: Invalid content length received from server.");
                responseString = "OTA_BAD_LENGTH";
            } else if (!Update.begin(contentLength)) {
                debugLogln("  - Result:     FAILED | OTA Error: Not enough space.");
                responseString = "OTA_NO_SPACE";
            }
            else
            {
                debugLogln("  - OTA Update: Starting download of " + String(contentLength) + " bytes...");
                
                size_t written = 0;
                uint8_t buff[1024] = { 0 };

                // Manually read the body and write to Update
                while (httpClient.connected() || httpClient.available()) 
                {
                    // Check for network loss during download
                    if ((connectivityType == "0" && wifiStatus == 0) || (connectivityType == "1" && !modem.isGprsConnected())) {
                        debugLogln("  - Result:     FAILED | OTA Error: Network lost during download.");
                        Update.end(false);
                        responseString = "OTA_NET_LOST";
                        goto cleanup;
                    }

                    size_t len = httpClient.readBytes(buff, sizeof(buff));
                    
                    if (len > 0) {
                        if (Update.write(buff, len) != len) {
                            debugLogln("  - Result:     FAILED | OTA Error: Flash write failed.");
                            Update.end(false);
                            responseString = "OTA_WRITE_FAIL";
                            goto cleanup;
                        }
                        written += len;
                        // Optional: Add progress logging here
                    } else if (written == contentLength) {
                        // Successfully read all bytes
                        break;
                    } else {
                        vTaskDelay(pdMS_TO_TICKS(10));
                    }
                }

                if (written != contentLength) {
                    debugLogln("  - Result:     FAILED | OTA Error: Download incomplete. Expected " + String(contentLength) + ", got " + String(written));
                    Update.end(false);
                    responseString = "OTA_INCOMPLETE_DOWNLOAD";
                } else if (Update.end(true)) {
                    if(Update.isFinished()) {
                        debugLogln("  - Result:     SUCCESS | OTA Update Completed & Verified.");
                        responseString = "OTA_SUCCESS";
                    } else {
                        debugLogln("  - Result:     FAILED | OTA Error: Update.end() successful, but isFinished() is false.");
                        responseString = "OTA_INCOMPLETE";
                    }
                } else {
                    debugLogln("  - Result:     FAILED | OTA Error Code: " + String(Update.getError()));
                    responseString = "OTA_ERROR";
                }
            }
        }
        else
        {
            if (statusCode < 0) { debugLogln("  - Result:     FAILED | Code: " + String(statusCode)); }
            else { debugLogln("  - Result:     FAILED | Server Error Code: " + String(statusCode)); }
            responseString = "OTA_START_FAILED_" + String(statusCode);
        }

    cleanup: // Label for cleanup path
        httpClient.stop();
        httpMethodTaken = 0;
        xSemaphoreGive(xHttpMutex);
        debugLogln("==============================================================================");
        return responseString;
    }
    else
    {
        debugLogln("\n--> DEADLOCK DETECTED: HTTP mutex busy >5s! Request [" + String(callerName) + "] blocked.");
        httpMethodTaken = 0;
        return "MUTEX_TIMEOUT_DEADLOCK";
    }
}

bool Devsbot::postDataToServer(uint8_t slaveid, uint8_t virtualpin, bool Status)
{
    uint8_t postflag = 0;
    
    // Check connectivity before trying to send
    if ((connectivityType == "0" && wifiStatus == 1) || (connectivityType == "1" && modem.isGprsConnected()))
    {
        Serial.printf("##############post data to Server###############\n");
        String ledStatusResponse;
        
        String ledStatusRequest = "slave_id=" + String(slaveid) + "&gateway_api_id=" + devsbotAuthToken + "&pin=" + String(virtualpin) + "&activity_status=" + Status;
        Serial.print("ledStatusRequest : "); Serial.println(ledStatusRequest);

        // Use new generic sendHttpRequest
        ledStatusResponse = sendHttpRequest(
            clientConnectivity,
            ledStartStopApiURL,
            ledStatusRequest,
            "POST",
            "application/x-www-form-urlencoded",
            "postDataToServer_Relay" // callerName
        );

        Serial.printf("led status posted response: %s\n\n", ledStatusResponse.c_str());

        // Check if response is valid JSON (i.e., not an error code)
        if (ledStatusResponse.startsWith("{"))
        {
            DeserializationError error = deserializeJson(doc, ledStatusResponse);
            if (!error)
            {
                int apiJsonResponse = doc["status"].as<int>();
                if (apiJsonResponse == 201 || apiJsonResponse == 0)
                {
                    postflag = 1;
                }
            }
        }
    }
    else
    {
        Serial.println("Network disconnected, can't post to Server");
        postflag = 0;
    }

    return postflag;
}


void Devsbot:: AuthToken(const char* authToken) // authtoken is sent form a macro hardcoded
{
  // deviceLog("Device connected to:  " + String(WiFi.SSID()) + "password: " + String(WiFi.psk()));

  if(authToken == NULL || SPIFFS.exists("/Devsbot_Document.json"))
  {
    if(SPIFFS.exists("/Devsbot_Document.json"))
    {
      debugLogln("Device file available...!\n");
      if (SPIFFS.exists("/meter_Address.json"))
      {
        meterAddressData();
        meterAddInSpiff=1;
      }
      else
      {
        debugLogln("meter Address json not exist in spiff");
        deviceLog("meter Address json not exist in spiff");
        meterAddressInit();
        meterAddressData();
      }
      widgetPinInitialize();
      socketIOConnection();
      //deviceLog("macid: "  + String(WiFi.macAddress()));
      Loop();

      
    }
    else // if authtoken is null device in developer mode .we need to pass the macid .from application we get a authtoken 
    {
      debugLogln("Device in developer mode...!\n");      
      debugLogln("Device provisioning initiates...!\n");
      if(AuthTokenAPI())
      { // get authtoken if cluster id alone given
        deviceProvision();
        deviceProvisionData();
        meterAddressInit();
        widgetBegin();
      }
      ESP.restart();
    }
  }

  else /** authtoken is given in device , device is provisioning for first time */
  {
    debugLogln("Authtoken exist...!");
    deviceProvision(); //make a provison request if no data present in spiff
    deviceProvisionData();
    widgetBegin();
    ESP.restart();
  }
}

/*void Devsbot::reconnectingToWifi()
{
  debugLogln("reconnecting to Wifi...");
  WiFi.disconnect(true);//delete a old wifi config
  delay(100);
  debugLogln("device disconnected form a network");
  if(deviceSsid=="" && devicePassword=="")
  {
    debugLog("trying for userwifi ");debugLogln(deviceSsid);
    if(userSsid!= NULL)
    {
      debugLog("Connecting to user Wi-Fi...\n");
      WiFi.begin(userSsid, userPassword);
      wifiConnectionChecking();
    }
    if(wifiStatus!=1 && deviceSsid != "") //got from preprovision
    {
      debugLog("Connecting to devsbot webzone Wi-Fi...\n");
      WiFi.begin(deviceSsid.c_str(), devicePassword.c_str());
      wifiConnectionChecking();
    }

    if(wifiStatus!=1  && devsbotDefaultSsid != NULL)
    {
      debugLog("Connecting to devsbot default Wi-Fi...\n");
      WiFi.begin(devsbotDefaultSsid, devsbotDefaultPassword);
      wifiConnectionChecking();
    }

  }
  else
  {
    debugLog("trying for webzone wifi ");debugLogln(deviceSsid);
    if(wifiStatus!=1 && deviceSsid != "") //got from preprovision
    {
      debugLog("Connecting to devsbot webzone Wi-Fi...\n");
      WiFi.begin(deviceSsid.c_str(), devicePassword.c_str());
      wifiConnectionChecking();
    }

    if(wifiStatus!=1 && userSsid != NULL)
    {
      debugLog("Connecting to user Wi-Fi...\n");
      WiFi.begin(userSsid,userPassword);
      wifiConnectionChecking();
    }
    if(wifiStatus!=1  && devsbotDefaultSsid != NULL)
    {
      debugLog("Connecting to devsbot default Wi-Fi...\n");
      WiFi.begin(devsbotDefaultSsid, devsbotDefaultPassword);
      wifiConnectionChecking();
    }
  }
  
}*/


void Devsbot::wifiAfterProvision()
{ 
  debugLogln("wifiAfterProvision begin");
  if(deviceSsid!=devsbotSsid || devicePassword!=devsbotPassword)
  {
    debugLogln("devicessid and devsbotssid is not same");
    deviceLog("devicessid and devsbotssid is not same");
    WiFi.disconnect(); //disconnected from previously connected network/
    //while(wifiStatus!=0){}
    //vTaskDelay(500/portTICK_PERIOD_MS);
    delay(100);
    while(wifiStatus==1)
    {
      debugLogln("disconnecting form a previous connected network");
    }
    debugLogln("device disconnected from previously connected network");
    deviceSsid=devsbotSsid; //got a value form provision webzone. 
    devicePassword=devsbotPassword;
    if(userSsid!=NULL && userPassword!=NULL)
    {
      wifiBegin(userSsid,userPassword);
    }
    else
    {
      wifiBegin(NULL,NULL);
    }
  }
  else
  {
    debugLogln("devicessid and devsbotssid is same continue with connected network");
  }
  debugLogln("wifiAfterProvision End");
}


bool Devsbot::AuthTokenAPI()
{
    String authTokenRequest = "mac_id=" + WiFi.macAddress();
    
    String authtokenResponse = sendHttpRequest(
        clientConnectivity,
        AuthTokenApiURL,
        authTokenRequest,
        "POST",
        "application/x-www-form-urlencoded",
        "AuthTokenAPI_Provision" // callerName
    );

    debugLog("Authtoken response :"); debugLogln(authtokenResponse);

    // Check for valid JSON response
    if (authtokenResponse.startsWith("{"))
    {
        DeserializationError error = deserializeJson(doc, authtokenResponse);
        if (!error)
        {
            String status = doc["status"];
            if (status == "201")
            {
                String authToken = doc["cluster_api_id"];
                RWToEEPROM(authToken.c_str());
                debugLogln("Authentication token: " + devsbotAuthToken + "\n");
                return true;
            }
            else
            {
                debugLogln("Authentication token not received...!\n");
                ESP.restart();
            }
        }
        else
        {
            debugLogln("API response file error\n");
            return false;
        }
    }
    else
    {
        debugLogln("Authtokenapi responsecode: " + authtokenResponse);
        return false;
    }
    debugLogln("AuthTokenAPI End");
    return false; // Should not reach here
}


bool Devsbot::deviceProvision()
{
    debugLogln("Device provision starts...!\n"); debugLog("Authtoken => " + devsbotAuthToken + "\n");

    if (devsbotAuthToken.length() == 10)
    {
        String deviceProvisionAPI = deviceProvisionURL + "?gateway_api_Id=" + String(devsbotAuthToken);
        debugLogln("Device provision request => " + deviceProvisionAPI + "\n");

        String provisionResponse = sendHttpRequest(
            clientConnectivity,
            deviceProvisionAPI,
            "", // No payload for GET
            "GET",
            "application/x-www-form-urlencoded",
            "deviceProvision_Config" // callerName
        );
        
        debugLog("apiresponse String : "); debugLogln(provisionResponse);

        if (provisionResponse.startsWith("{"))
        {
            DeserializationError error = deserializeJson(doc, provisionResponse);
            if (!error)
            {
                int responseStatus = doc["status"].as<int>();

                if (responseStatus != 200)
                {
                    debugLogln("device not provisioned response status is not 200");
                    return false;
                }
                
                if (SPIFFS.exists("/Devsbot_Document.json"))
                    SPIFFS.remove("/Devsbot_Document.json");
                
                File file = SPIFFS.open("/Devsbot_Document.json", "w");
                if (!file)
                {
                    Serial.println("Failed to open a provision file for writing");
                    return false;
                }
                file.print(provisionResponse);
                file.close();
                debugLogln("Device Provisioned...!\n");
                deviceLog("Device Provisioned...!\n");
                return true;
            }
            else
            {
                debugLogln("apiResponse data file error\n");
                deviceLog("DeserializationError in deviceProvision" + String(error.f_str()));
                return false;
            }
        }
        else
        {
            debugLogln("deviceProvision responsecode: " + provisionResponse);
            deviceLog("deviceProvision responsecode: " + provisionResponse);
            return false;
        }
    }
    else
    {
        debugLog("Error in parsing a devsbotAuthToken length : "); debugLogln(devsbotAuthToken.length());
        deviceLog("Error in parsing a devsbotAuthToken length : " + devsbotAuthToken + "\n");
        return false;
    }
}


void Devsbot:: deviceProvisionData()
{
  debugLogln("deviceProvisionData begin");

  if (SPIFFS.exists("/Devsbot_Document.json"))
  {
    File file = SPIFFS.open("/Devsbot_Document.json", "r");

    while (file.available())
    {
      provisionData= file.readStringUntil('\n');
    }    
    file.close();

    debugLogln("Read device provision data=> "+ provisionData+"\n");
    DeserializationError error = deserializeJson(doc, provisionData);

    if (!error)
    {
      
      jwtToken=doc["jwttoken"].as<String>();
      //jwtToken=doc["authtoken"].as<String>();

      devsbotconnectivity= doc["Id"].as<uint8_t>();

      // String postSsid="";
      // postSsid=doc["SSID"].as<String>();
      devsbotSsid=doc["SSID"].as<String>();
      debugLogln("Devsbot SSID=> "+ String(devsbotSsid)+ "\n");
      
      // String postPassword="";
      // postPassword=doc["password"].as<String>();

      devsbotPassword=doc["password"].as<String>();
      debugLogln("Devsbot password=> "+ String(devsbotPassword)+ "\n");

      // devsbotGprsApn = doc["devsApn"].as<String>();

      String heartBeat=doc["heartbeat"];
      heartBeatInterval=heartBeat.toInt();
      debugLogln("heartBeatInterval=> "+ String(heartBeatInterval)+ "\n");

      instantaneousReading= doc["live_data"];
      debugLogln("instantaneousReading=> "+ String(instantaneousReading)+ "\n");

      String dataInterval=doc["data_interval"];
      completeJsonReading=dataInterval.toInt();
      debugLogln("completeJsonReading=> "+ String(completeJsonReading)+ "\n");

      storeDataToSd=doc["store_type"].as<bool>();

      if(storeDataToSd)
        deviceLog("storeDataToSd is set to 1");




      //mtrMake=doc["device_Model"].as<uint8_t>();

      // JsonArray jsondevicemodel=doc["device_Model"];
      // uint8_t i;
      // for(i=0;i<jsondevicemodel.size();i++)

      // numSlave=doc["slave_id_count"];
      // Serial.print("no of slaves : ");Serial.println(numSlave);

      // JsonArray slaveId;
      // slaveId.clear(); //clear the past value in a array
      // slaveId = doc["slave_id"];
      // Serial.print("no of slave : ");Serial.println(slaveId.size());

      // memset(slaveIdArray, 0, sizeof(slaveIdArray));//clear the past array value 

      // for (uint8_t i = 0; i < slaveId.size(); i++) 
      // {
      //   slaveIdArray[i] = slaveId[i]; // Assuming values are within the byte range (0-255)
      //   Serial.println(slaveIdArray[i]); // Printing the values to the serial monitor
      // }

    // if(connectivity==0)
    //   wifiAfterProvision();

      //readNetworkData(); //by calling a read network data device ssid ,pass,connectivity got updated
      // /** store a ssid ,pass ,connectivity to a common file */
      // if((devsbotSsid != "") && ((deviceconnectivity != devsbotconnectivity) || (preSsid != devsbotSsid) || (prePassword != devsbotPassword)))
      //   saveNetworkData(devsbotSsid,devsbotPassword,apnName,String(devsbotconnectivity));
      

    }
    else
    {
      debugLogln("Provision data file error\n");
    }

  }
  debugLogln("deviceProvisionData End");
}

// ============================================================================
// UPDATED: saveNetworkData() - Fixes APN not updating/clearing
// ============================================================================
void Devsbot::saveNetworkData(String ssid, String password, String apn, String type)
{
  String saveNetworkData = "";
  StaticJsonDocument<512> netDoc;
  
  if (SPIFFS.exists("/network_data.json"))
      SPIFFS.remove("/network_data.json"); 

  Serial.print("ssid : "); Serial.println(ssid);
  Serial.print("pass : "); Serial.println(password);
  Serial.print("apn : "); Serial.println(apn);
  Serial.print("type : "); Serial.println(type);

  File file = SPIFFS.open("/network_data.json", "w");
  if (!file)
  {
    Serial.println("Failed to open network_data.json for writing.");
    return;
  }
 
  // FIXED LOGIC:
  // 1. If setting GPRS (Type 1), ALWAYS save the provided APN (even if empty).
  //    This allows you to clear "jionet" and rely on auto-detection.
  // 2. If setting WiFi (Type 0) but no creds provided, revert to old settings.
  
  if (type == "1") 
  {
      // GPRS Configuration
      netDoc["connectivity"] = "1";
      netDoc["apn"] = apn; // Directly save what was sent (allows clearing APN)
      
      // Keep existing WiFi settings just in case
      netDoc["ssid"] = cnfSsid;
      netDoc["password"] = cnfPass;
  }
  else if (type == "0")
  {
      // WiFi Configuration
      if (ssid == "" || password == "") {
          // Invalid WiFi config -> Keep old settings
          netDoc["ssid"] = cnfSsid;
          netDoc["password"] = cnfPass;
          netDoc["connectivity"] = connectivityType; // Keep old type
      } else {
          netDoc["ssid"] = ssid;
          netDoc["password"] = password;
          netDoc["connectivity"] = "0";
      }
      // Keep existing APN
      netDoc["apn"] = deviceGprsApn;
  }
  
  netDoc["apssid"] = apSSID;

  if (serializeJson(netDoc, saveNetworkData) == 0) 
    Serial.println("Failed to write to file");
  else 
    Serial.println("JSON saved successfully");
  
  Serial.print("saveNetworkData : "); Serial.println(saveNetworkData);
  file.print(saveNetworkData);
  file.close();

  if (SPIFFS.exists("/Devsbot_Document.json") && ApNetworkFlag == 0)
  {
    readNetworkData();
    connectToNetwork();
  }
  else
  {
    Serial.println("Network data saved, restarting ESP32...");
    delay(1000);
    ESP.restart(); 
  }
}




bool Devsbot:: devicePreProvisionData()
{
  bool provisionNotExist=1;

  if (SPIFFS.exists("/Devsbot_Document.json"))
  {
    File file = SPIFFS.open("/Devsbot_Document.json", "r");

    while (file.available())
    {
      provisionData= file.readStringUntil('\n');
    }    
    file.close();

    debugLogln("Read device pre provision data=> "+ provisionData+"\n");

    DeserializationError error = deserializeJson(doc, provisionData);
    
    if (!error)
    {
      if(devsbotAuthToken=="") //authtoken alredy readed form EEPROM
      {
        debugLogln("read authtoken from EEPROM");
        ReadOnlyEEPROM();
        // debugLogln("Authtoken not read from EEPROM \n");
        // String authToken = doc["device_auth_token"];
        // devsbotAuthToken = authToken;
        // debugLogln("Device AuthToken=> "+ devsbotAuthToken+"\n");
      }

      jwtToken = doc["jwttoken"].as<String>();

      deviceconnectivity= doc["Id"].as<uint8_t>();

      preSsid=doc["SSID"].as<String>();
      debugLogln("deviceSsid=> "+ String(preSsid)+ "\n");

      prePassword=doc["password"].as<String>();
      debugLogln("devicePassword=> "+ String(prePassword)+ "\n");

     
      heartBeatInterval=doc["heartbeat"].as<int>();
      debugLogln("heartBeatInterval=> "+ String(heartBeatInterval) + "\n");


      instantaneousReading=doc["live_data"].as<bool>();

      completeJsonReading=doc["data_interval"].as<int>();//variable to read a modbusdata interval

      storeDataToSd=doc["store_type"].as<bool>();

      provisionNotExist=0;

      // numSlave=doc["slave_id_count"].as<uint8_t>();
      // Serial.print("no of slaves : ");Serial.println(numSlave);

      // JsonArray slaveId = doc["slave_id"];
      // Serial.print("no of slave : ");Serial.println(slaveId.size());
  
      // for (uint8_t i = 0; i < slaveId.size(); i++) 
      // {
      //   slaveIdArray[i] = slaveId[i]; // Assuming values are within the byte range (0-255)
      //   Serial.println(slaveIdArray[i]); // Printing the values to the serial monitor
      // }

    }
    else
    {
      debugLogln("Devsbot provisiondata file error\n");
    }

  }
  else
  {
    debugLogln("preprovision No file in spiff \n");
  }

  Serial.print("provisionNotExist ");Serial.println(provisionNotExist);

  return provisionNotExist;
}


/*void Devsbot ::wifiConnectionChecking(String ssid,String passwrd)
{
  WiFi.begin(ssid.c_str(),passwrd.c_str());
  Serial.printf("wifi connection cheking begin..\n");
  uint64_t wifiStartMillis = millis();
  uint64_t wifiEndMillis = wifiStartMillis + wifiWating;
  if(wifiStatus != 1)
  {
    while(wifiStartMillis <= wifiEndMillis)
    {
      wifiStartMillis = millis();
      if (wifiStatus == 1)
      {
        debugLog("Device connected to: ");debugLogln(WiFi.SSID());
        delay(100);
        //vTaskDelay(200/portTICK_PERIOD_MS);
        debugLog("device local IP : ");debugLogln(WiFi.localIP());
       // deviceLog("Device connected to:  " + String(WiFi.SSID()));
        break;
      }
    }
  }
  Serial.printf("wifi connection End..\n");
}*/


bool Devsbot::getNetworkDetails()
{
    /** initially start the device in AP and STA mode */
  debugLogln("starting a device AP_STA mode");
  if (SPIFFS.exists("/network_data.json"))
    readNetworkData(); //get a AP ssid form here

  WiFi.mode(WIFI_AP_STA);
  // apSSID = apSSID + "-" + String(WiFi.macAddress());
  Serial.println("AP ssid: " + apSSID + WiFi.macAddress());
  WiFi.softAP((apSSID + WiFi.macAddress()).c_str(), apPassword);
    // Serve the configuration page in esp32

  /** Serve the configuration page runs in ESP32 */
        //  { String html = R"rawliteral(<!DOCTYPE html><html lang="en"><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width, initial-scale=1.0"><title>NTS IoT Gateway</title><style>body { font-family: Arial, sans-serif; padding: 20px; background-color: #f4f4f4; } h2, h3 { color: #0056b3; } form { margin-bottom: 20px; } label { display: block; margin: 10px 0 5px; font-weight: bold; } input, select { margin: 5px 0; padding: 10px; width: 100%; border: 1px solid #ccc; border-radius: 5px; } .btn { margin-top: 10px; padding: 10px 20px; color: white; background-color: #0073e6; border: none; border-radius: 5px; cursor: pointer; } .btn:hover { background-color: #0056b3; } .container { max-width: 600px; margin: auto; background: white; padding: 20px; border-radius: 10px; box-shadow: 0 0 10px rgba(0, 0, 0, 0.1); } #serialMonitor { background-color: #1e1e1e; color: #00ff00; padding: 10px; border-radius: 5px; height: 200px; overflow-y: auto; font-family: monospace; margin-top: 20px; } .monitor-controls { margin-top: 10px; display: flex; gap: 10px; } .timestamp { color: #888; margin-right: 8px; }</style></head><body><div class="container"><h2>NTS IoT Gateway</h2><p>Hardware version-V1.0/Firmware version-V1.0</p><form action="/provision" method="post"><h3>Provision</h3><label for="connectivity">Connectivity Type:</label><select id="connectivity" name="connectivity" required><option value="wifi">Wi-Fi</option><option value="gprs">GPRS</option><option value="ethernet">Ethernet</option></select><h3>Wi-Fi Configuration</h3><label for="ssid">SSID:</label><input type="text" id="ssid" name="ssid" placeholder="Enter SSID"><label for="password">Password:</label><input type="text" id="password" name="password" placeholder="Enter Password"><h3>GPRS Configuration</h3><label for="apn">APN:</label><select id="apn" name="apn"><option value="">None</option><option value="airtelgprs.com">Airtel</option><option value="jionet">Jio</option><option value="www">VI</option><option value="custom">Custom</option></select><input type="text" id="customApn" name="customApn" placeholder="Enter Custom APN" style="display: none;"><script>const apnDropdown = document.getElementById('apn');const customApnInput = document.getElementById('customApn');apnDropdown.addEventListener('change', function () {if (apnDropdown.value === 'custom') {customApnInput.style.display = 'block';customApnInput.required = true;} else {customApnInput.style.display = 'none';customApnInput.value = '';customApnInput.required = false;}});</script><h3>Ethernet Configuration</h3><label for="ip">IP Address:</label><input type="text" id="ip" name="ip" placeholder="Enter IP Address"><label for="gateway">Gateway:</label><input type="text" id="gateway" name="gateway" placeholder="Enter Gateway"><label for="subnet">Subnet:</label><input type="text" id="subnet" name="subnet" placeholder="Enter Subnet"><button type="submit" class="btn">Provision</button></form><form action="/remove" method="post"><button type="submit" class="btn">Remove Provision Data</button></form><h3>Debug Console</h3><div id="serialMonitor"></div><div class="monitor-controls"><button onclick="clearMonitor()" class="btn">Clear</button><button onclick="toggleAutoscroll()" id="autoscrollBtn" class="btn">Disable Autoscroll</button></div></div><script>const serialMonitor = document.getElementById('serialMonitor');let autoscroll = true;const wsProtocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';const ws = new WebSocket(wsProtocol + '//' + window.location.host + '/ws');function getTimestamp() {const now = new Date();return now.toLocaleTimeString();}function appendMessage(message, color = '#00ff00') {const newLine = document.createElement('div');const timestamp = document.createElement('span');timestamp.className = 'timestamp';timestamp.textContent = `[${getTimestamp()}]`;const messageSpan = document.createElement('span');messageSpan.textContent = message;messageSpan.style.color = color;newLine.appendChild(timestamp);newLine.appendChild(messageSpan);serialMonitor.appendChild(newLine);if (autoscroll) {serialMonitor.scrollTop = serialMonitor.scrollHeight;}while (serialMonitor.childNodes.length > 100) {serialMonitor.removeChild(serialMonitor.firstChild);}}function clearMonitor() {serialMonitor.innerHTML = '';appendMessage('Monitor cleared', '#ffff00');}function toggleAutoscroll() {autoscroll = !autoscroll;const btn = document.getElementById('autoscrollBtn');btn.textContent = autoscroll ? 'Disable Autoscroll' : 'Enable Autoscroll';appendMessage(`Autoscroll ${autoscroll ? 'enabled' : 'disabled'}`, '#ffff00');}ws.onmessage = function(event) {appendMessage(event.data);};ws.onclose = function() {appendMessage('WebSocket Connection Closed', '#ff0000');};ws.onerror = function() {appendMessage('WebSocket Error Occurred', '#ff0000');};document.querySelector('form[action="/provision"]').addEventListener('submit', function(e) {appendMessage('Submitting provision data...', '#00ffff');});document.querySelector('form[action="/remove"]').addEventListener('submit', function(e) {appendMessage('Removing provision data...', '#ff9900');});</script></body></html>)rawliteral";
  myserver.on("/", HTTP_GET, [](AsyncWebServerRequest *request)
             { String html = R"rawliteral(<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>ESP32 Configuration</title>
    <style>
        body {
            font-family: Arial, sans-serif;
            padding: 20px;
            background-color: #f4f4f4;
        }
        .container {
            max-width: 600px;
            margin: auto;
            background: white;
            padding: 20px;
            border-radius: 10px;
            box-shadow: 0 0 10px rgba(0, 0, 0, 0.1);
        }
        h2, h3 { color: #0056b3; }
        .btn {
            margin-top: 10px;
            padding: 10px 20px;
            color: white;
            background-color: #0073e6;
            border: none;
            border-radius: 5px;
            cursor: pointer;
        }
        .btn:hover { background-color: #0056b3; }
        input, select {
            margin: 5px 0;
            padding: 10px;
            width: 100%;
            border: 1px solid #ccc;
            border-radius: 5px;
        }
        label {
            display: block;
            margin: 10px 0 5px;
            font-weight: bold;
        }
        
          .heading-text h1{
          display: flex;
          align-items: center;
          justify-content: center;
          color: #3b52a6;
          font-weight: 700;
          text-transform: uppercase;
        }

    </style>
</head>
<body>
    <div class="heading-text">
        <h1>Niraltek Solutions Private Limited</h1>
    </div>
  
    <div class="container">
        <h2>NTS IoT Gateway</h2>
        <p>HW: V1.0 | FW: V1.0</p>
        <div id="wifiStatusSection">
            <h3>Wi-Fi Status</h3>
            <p id="wifiStatus">Checking...</p>
        </div>

        <form action="/provision" method="post">
            <h3>AP Configuration</h3>
            <label for="ap_ssid">AP SSID:</label>
            <input type="text" id="ap_ssid" name="ap_ssid">


            <h3>Network Configuration</h3>
            <label for="connectivity">Connectivity Type:</label>
            <select id="connectivity" name="connectivity" required>
                <option value="0">Wi-Fi</option>
                <option value="1">GPRS</option>
                <option value="2">Ethernet</option>
            </select>

            <div id="wifi-config">
                <h3>Wi-Fi Settings</h3>
                <label for="ssid">SSID:</label>
                <input type="text" id="ssid" name="ssid">
                <label for="password">Password:</label>
                <input type="text" id="password" name="password">
            </div>

            <div id="gprs-config">
                <h3>GPRS Settings</h3>
      <label for="apn">APN:</label>
      <select id="apn" name="apn">
        <option value="">None</option>
        <option value="airtelgprs.com">Airtel</option>
        <option value="jionet">Jio</option>
        <option value="www">VI</option>
        <option value="custom">Custom</option>
      </select><input type="text" id="customApn" name="customApn" placeholder="Enter Custom APN" style="display: none;">
            </div>

            <div id="ethernet-config">
                <h3>Ethernet Settings</h3>
                <label for="ip">IP Address:</label>
                <input type="text" id="ip" name="ip">
                <label for="gateway">Gateway:</label>
                <input type="text" id="gateway" name="gateway">
                <label for="subnet">Subnet:</label>
                <input type="text" id="subnet" name="subnet">
            </div>

            <button type="submit" class="btn">Save Configuration</button>
        </form>

        <form action="/remove" method="post">
            <button type="submit" class="btn">ESP Restart</button>
        </form>
    </div>

    <script>
        function updateWifiStatus() {
            fetch('/wifi/status')
                .then(response => response.json())
                .then(data => {
                    const statusElement = document.getElementById('wifiStatus');
                    if (data.status === "Online") {
                        statusElement.innerHTML = `
                            <strong>Status:</strong> ${data.status}<br>
                            <strong>Network:</strong> ${data.network}<br>
                            <strong>Signal:</strong> ${data.rssi} dBm<br>
                            <strong>IP:</strong> ${data.ip}
                        `;
                    } else {
                        statusElement.innerHTML = `<strong>Status:</strong> ${data.status}`;
                    }
                })
                .catch(error => {
                    console.error('Error:', error);
                    document.getElementById('wifiStatus').textContent = 'Error fetching status';
                });
        }

        // Update status every 5 seconds
        setInterval(updateWifiStatus, 5000);
        updateWifiStatus();
        
        const apnDropdown = document.getElementById('apn');
        const customApnInput = document.getElementById('customApn');
        apnDropdown.addEventListener('change',
          function () {
            if (apnDropdown.value === 'custom') {
              customApnInput.style.display = 'block';
              customApnInput.required = true;
            } else {
              customApnInput.style.display = 'none';
              customApnInput.value = ''; customApnInput.required = false;
            }
          })
        
        
    </script>
</body>
</html>)rawliteral";
             request->send(200, "text/html", html); });
  // Handle form submission
  myserver.on("/wifi/status", HTTP_GET, [](AsyncWebServerRequest *request) {
        StaticJsonDocument<128> doc;
        if (WiFi.status() == WL_CONNECTED) 
        {
          doc["status"] = "Online";
          doc["network"] = WiFi.SSID();
          doc["rssi"] = WiFi.RSSI();
          doc["ip"] = WiFi.localIP().toString();
        } 
        else 
        {
          doc["status"] = "Offline";
          doc["network"] = "";
          doc["rssi"] = "";
          doc["ip"] = "";
        }
        String response;
        serializeJson(doc, response);
        request->send(200, "application/json", response);
    });
  myserver.on("/provision", HTTP_POST, handleProvision);
  myserver.on("/remove", HTTP_POST, [](AsyncWebServerRequest *request) {
    ESP.restart();
    request->send(200, "text/plain", "Provision data removed.");
  });

  myserver.begin();

  /** initialize a esp32 to act in AP mode  */
  if (SPIFFS.exists("/network_data.json"))
  {
    /** this function won't return until it got connected to a network **/
    // readNetworkData(); 
    return connectToNetwork();
  }
  else
    return 0;
}

void Devsbot :: disconnectFromNetwork() 
{
  Serial.println("Disconnecting from Network...");
  if(wifiStatus==1)
  {
    WiFi.disconnect();
    delay(200);
  }
  if(modem.isGprsConnected()) 
  {
      modem.gprsDisconnect();
      delay(200);
  }
}

bool Devsbot :: readNetworkData()
{
  bool networkReadSuccess=0;
  StaticJsonDocument<512> netDoc;
  String networkString="";
  Serial.println("reading network Data...");
  File file = SPIFFS.open("/network_data.json", "r");
  if (!file)
  {
    Serial.println("fail to open a networkData file ");
    return networkReadSuccess;
  }

  while (file.available())
  {
    networkString= file.readStringUntil('\n');
  } 
  DeserializationError error = deserializeJson(netDoc,networkString);
  file.close();
  
  if(!error)
  {
   cnfSsid = netDoc["ssid"].as<String>();
   cnfPass = netDoc["password"].as<String>();
   deviceGprsApn = netDoc["apn"].as<String>(); // LOAD APN
   connectivityType = netDoc["connectivity"].as<String>();
   apSSID = netDoc["apssid"].as<String>();
  
    Serial.println("connectivityType : " +  connectivityType);
    Serial.println("ssid : " + cnfSsid);
    Serial.println("apn : " + deviceGprsApn);
    networkReadSuccess=1;
  }
  else
    Serial.printf("deserialization error in storing a network credentials\n");

  return networkReadSuccess;
}


// ============================================================================
// UPDATED: connectToNetwork() - Removes hardcoded fallback
// ============================================================================
bool Devsbot::connectToNetwork()
{
  bool connectionSucess = 0;
  disconnectFromNetwork();
  clientConnectivity = nullptr;

  if (connectivityType == "0") // WiFi
  { 
    Serial.println("Connecting via WiFi...");
    // ... (WiFi logic remains same) ...
    if(cnfSsid != "" && cnfPass != "" ) {
      while(wifiStatus != 1) {
        wifiConnectionChecking(cnfSsid, cnfPass);
        if(wifiStatus == 1) {
            connectionSucess = 1;
            clientConnectivity = &wifiClient;
        }
        if(storeDataToSd) break;
      }
    }
  }
  else if (connectivityType == "1") // GPRS
  {
    Serial.println("Connecting via GPRS...");
    
    // FIXED: Pass the raw APN from memory. 
    // If deviceGprsApn is empty (""), check4Gmodule will automatically 
    // try "jionet", "airtelgprs.com", etc.
    String apnToUse = deviceGprsApn; 
    
    if(check4Gmodule(apnToUse)) 
    {
        Serial.println("[GPRS] Connection established. Stabilizing for 3 seconds...");
        delay(3000);
        
        if(modem.isGprsConnected()) {
            connectionSucess = 1;
            clientConnectivity = &gsmclient;
            Serial.println("[GPRS] Connection stable and ready.");
        } else {
            Serial.println("[GPRS] ERROR: Connection dropped during stabilization!");
            clientConnectivity = nullptr;
            diagnoseModemIssues(); 
        }
    }
    else
    {
        Serial.println("[GPRS] Connection failed!");
        diagnoseModemIssues();
    }
  }
  else 
  {
    Serial.println("connectivity is empty or invalid");
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(apSSID.c_str(), apPassword);
  }
  return connectionSucess;
}


void Devsbot :: handleProvision(AsyncWebServerRequest *request)
{
    String connectivity = request->getParam("connectivity", true)->value();
    String ssid = request->hasParam("ssid", true) ? request->getParam("ssid", true)->value() : "";
    String password = request->hasParam("password", true) ? request->getParam("password", true)->value() : "";
    String ap_ssid = request->hasParam("ap_ssid", true) ? request->getParam("ap_ssid", true)->value() : "";
    
    // Get APN, handle custom case if needed (logic was in JS but data comes here)
    String apn = request->hasParam("apn", true) ? request->getParam("apn", true)->value() : "";
    if(request->hasParam("customApn", true)) {
        String custom = request->getParam("customApn", true)->value();
        if(custom != "") apn = custom;
    }

    Serial.println("Received provisioning data:");
    Serial.println("Connectivity Type: " + connectivity);
    Serial.println("SSID: " + ssid);
    Serial.println("APN: " + apn);

    dBot.ApNetworkFlag=1;
    if(ap_ssid!="")
    {
      dBot.apSSID="";
      dBot.apSSID=ap_ssid;
    }
    
    // Pass correct 4 arguments
    dBot.saveNetworkData(ssid, password, apn, connectivity);

    request->send(200, "text/html", "<h3>Saving configuration and restarting...</h3>");
    delay(1000);
    ESP.restart();
}


void Devsbot::deviceFirmwareUpdate()
{
  if (devsbotFirmwareVersion > deviceFirmwareVersion)
  {
    debugLogln("The device is going to update the firmware\n");
    deviceLog("The device is going to update the firmware");
    firmwareUpdate(); // This calls the function we updated
  }


  else if (devsbotFirmwareVersion < deviceFirmwareVersion)
  {
    debugLogln("The device is going to rollback the firmware\n");
    deviceLog("The device is going to rollback the firmware");
    firmwareUpdate(); // This calls the function we updated
  }
}


void Devsbot::firmwareUpdate()
{
  String devsbotOTA = devsbotOTAUpdateURL + "?cluster_api_Id=" + devsbotAuthToken + "&version=" + String(devsbotFirmwareVersion, 1);
  debugLogln("\nOTA Request=> " + devsbotOTA + "\n");

  // UPDATED to call the new generic OTA function
  String firmwareResponse = performOTAUpdate(
      clientConnectivity,     // Pass the active client (WiFi or GPRS)
      devsbotOTA,             // Endpoint
      "firmwareUpdate_OTA"    // Caller Name
  );

  Serial.print("firmwareResponse: "); Serial.println(firmwareResponse);

  if(firmwareResponse == "OTA_SUCCESS")
    firmwareVersionSend();
  else
    Serial.printf("firmwareupdate not success\n");
}

void Devsbot:: widgetBegin()
{
  debugLogln("Widget begin=> Devsbot widget version are checking...!\n");
  widgetAPI();
  widgetPinInitialize();
}

bool Devsbot::widgetAPI()
{
    debugLogln("widgetAPI begin");
    String devsbotWidgetAPI = devsbotWidgetURL + "?cluster_id=" + devsbotAuthToken;
    debugLogln(devsbotWidgetAPI + "\n");

    debugLogln("Widget Api GET requested to Server\n");
    String widgetResponse = sendHttpRequest(
        clientConnectivity,
        devsbotWidgetAPI,
        "", // No payload for GET
        "GET",
        "application/x-www-form-urlencoded",
        "widgetAPI_Config" // callerName
    );

    // Check for valid JSON array response
    if (widgetResponse.startsWith("["))
    {
        debugLogln("Widget API response=> " + widgetResponse + "\n");
        if (SPIFFS.exists("/Devsbot_Widget.json"))
            SPIFFS.remove("/Devsbot_Widget.json");
        
        File file = SPIFFS.open("/Devsbot_Widget.json", "w");
        while (!file) {}
        file.print(widgetResponse);
        file.close();

        while (!SPIFFS.exists("/Devsbot_Widget.json")) {}
        debugLogln("Device widget data updated...!\n");
        deviceLog("Device widget data updated\n");
        debugLogln("widgetAPI End");
        return true;
    }
    else
    {
        debugLogln("widget responsecode: " + widgetResponse);
        deviceLog("widget responsecode: " + widgetResponse);
        return false;
    }
}

void Devsbot:: widgetPinInitialize()
{
  debugLogln("widgetPinInitialize begin");
  digitalInputPin= "";
  digitalInputPullupPin= "";
  analogInputPin= "";

  if(SPIFFS.exists("/Devsbot_Widget.json"))
  {
    File file = SPIFFS.open("/Devsbot_Widget.json", "r");

    while (file.available())
    {
      widgetData= file.readStringUntil('\n');
    }    
    file.close();
    debugLogln("Read devsbot widget data=> "+ widgetData+"\n");

    DeserializationError error = deserializeJson(doc, widgetData);

    if (!error)
    {
      for (JsonVariant elem : doc.as<JsonArray>()) 
      {    
        String devsbotDatastreamName = elem["datastream_name"];
        String devsbotWidgetPinMode = elem["pinmode"];

        if (devsbotDatastreamName == "Digital" && devsbotWidgetPinMode == "INPUT")
        {

          JsonArray dI=elem["pin"];
          // for(int i=0;i<dI.size();i++)
          // {
          //   // buttonPins[i] = dI[i];
          //   // Serial.print("button : ");  Serial.println(buttonPins[i]);

          // }
          maduraSteelOn=1;
          deviceLog("maduraSteel flag is set to on");

          /*String dI = elem["pin"];
          digitalInputPin= dI;

          char setPin[digitalInputPin.length() + 1];
          digitalInputPin.toCharArray(setPin, digitalInputPin.length() + 1);
          const char* setDigitalInput = strtok(setPin, ",");
          while (setDigitalInput != NULL)
          {
            String digitalPin= String(setDigitalInput);
            pinMode(digitalPin.toInt(), INPUT);
            debugLogln("Digital Input=> "+ digitalPin+"\n");
            setDigitalInput = strtok(NULL, ",");
          }*/
        }

        if (devsbotDatastreamName == "Digital" && devsbotWidgetPinMode  == "INPUT_PULLUP")
        {

          // JsonArray dIP=elem["pin"];
          // for(int i=0;i<dIP.size();i++)
          // {
          //   // pinMode(dIP[i].as<int>(),INPUT_PULLUP);
          //   // pinMode(dIP[i].as<uint8_t>(),INPUT_PULLUP);
          // }



          /*String dIP = elem["pin"];
          digitalInputPullupPin= dIP;

          char setPin[digitalInputPullupPin.length() + 1];
          digitalInputPullupPin.toCharArray(setPin, digitalInputPullupPin.length() + 1);
          const char* setDigitalInputPullup = strtok(setPin, ",");
          while (setDigitalInputPullup != NULL)
          {
            String digitalPullupPin= String(setDigitalInputPullup);
            pinMode(digitalPullupPin.toInt(), INPUT_PULLUP);
            debugLogln("Digital Input Pullup=> "+ digitalPullupPin+"\n");
            setDigitalInputPullup = strtok(NULL, ",");
          }*/
        }

        if (devsbotDatastreamName == "Analog" && devsbotWidgetPinMode  == "INPUT")
        {

          // JsonArray aI=elem["pin"];
          // for(int i=0;i<aI.size();i++)
            // pinMode(aI[i].as<uint8_t>(),INPUT);
        


          /*String aI = elem["pin"];
          analogInputPin= aI;

          char setPin[analogInputPin.length() + 1];
          analogInputPin.toCharArray(setPin, analogInputPin.length() + 1);
          const char* setAnalogInput = strtok(setPin, ",");
          while (setAnalogInput != NULL)
          {
            String analogPin= String(setAnalogInput);
            pinMode(analogPin.toInt(), INPUT);
            debugLogln("Analog Input=> "+ analogPin+"\n");
            setAnalogInput = strtok(NULL, ",");
          }*/
        }

      }
    }
    else
    {
      debugLogln("Widget data file error\n");
      deviceLog("deserilization error in widgetpininitialization");
    }
    debugLogln("widgetPinInitialize End");
  }
}



// void Devsbot::firmwareUpdate()
// {
//   String devsbotOTA= devsbotOTAUpdateURL+ "?cluster_api_Id=" + devsbotAuthToken + "&version="+ String(devsbotFirmwareVersion, 1);
//   debugLogln("\nOTA Request=> "+ devsbotOTA+ "\n");
//   String firmwareResponse  =sendHttpRequest(clientConnectivity,devsbotOTA,"","OTA");

//   Serial.print("firmwareResponse: ");Serial.println(firmwareResponse);

//   if(firmwareResponse == "1")
//     firmwareVersionSend();
//   else
//     Serial.printf("firmwareupdate not success\n");

  



//   /*httpota.begin(devsbotOTA);
//   int httpCode = httpota.GET();
//   if (httpCode != HTTP_CODE_OK) 
//   {
//     Serial.printf("Failed to fetch firmware: %s\n", httpota.errorToString(httpCode).c_str());
//     deviceLog("fail to fetch a firmware response code : " + String(httpCode));
//     httpota.end();
//     return;
//   }
 
  
//   int contentLength = httpota.getSize();
//   bool canBegin = Update.begin(contentLength);

//   if (!canBegin) 
//   {
//     Serial.println("Not enough space to begin OTA");
//     httpota.end();
//     return;
//   }

//   WiFiClient* stream = httpota.getStreamPtr();
//   size_t written = 0;

//   const int chunkSize = 1024;
//   uint8_t buff[chunkSize] = {0};

//   while (httpota.connected() && written < contentLength) 
//   {
//     Serial.println("inside a while of httpota");
//     size_t available = stream->available();
//     Serial.print("available");Serial.println(available);
//     if (available) 
//     {
//       size_t len = stream->readBytes(buff, ((available > sizeof(buff)) ? sizeof(buff) : available));
//       Serial.print("len : ");Serial.println(len);
//       size_t writtenThisChunk = Update.write(buff, len);
//       Serial.print("writtenThisChunk");Serial.println(writtenThisChunk);
//       if (writtenThisChunk != len) 
//       {
//         Serial.println("Failed to write the received chunk to flash");
//         httpota.end();
//         Update.end();
//         break;
//       }
//       written += writtenThisChunk;
//       Serial.printf("Written: %u/%u bytes\n", written, contentLength);
//       Serial.println();
//     }
//     vTaskDelay(10/portTICK_PERIOD_MS); // Small delay to allow other tasks
//   }

//   if (Update.end(true)) 
//   {
//     Serial.println("OTA update completed successfully");
//     if (Update.isFinished()) 
//     {
//       firmwareVersionSend();
//       Serial.println("Update successfully finished. Rebooting...");
//       ESP.restart();
//     } 
//     else 
//     {
//       Serial.println("Update not finished? Something went wrong!");
//       ESP.restart();
//     }
//   } 
//   else 
//   {
//     Serial.printf("Error Occurred. Error #: %u\n", Update.getError());
//     ESP.restart();
//   }

//   httpota.end();*/
// }




void Devsbot::firmwareVersionSend()
{
    String firmwareVersion = "device_auth_token=" + String(devsbotAuthToken) + "&version=" + String(devsbotFirmwareVersion, 1);
    debugLogln("firmwareVersionSend Api post requested to Server\n");
    
    String firmverSendResponse = sendHttpRequest(
        clientConnectivity,
        firmwareVersionURL,
        firmwareVersion,
        "POST",
        "application/x-www-form-urlencoded",
        "firmwareVersionSend_OTA" // callerName
    );

    debugLog("firmwareVersionSend : "); debugLogln(firmverSendResponse);

    if (firmverSendResponse.startsWith("{"))
    {
        DeserializationError error = deserializeJson(doc, firmverSendResponse);
        if (error)
        {
            debugLog(F("deserializeJson() failed: firmverSendResponse"));
            debugLogln(error.f_str());
            return;
        }

        int statusJson = doc["status"].as<int>();
        Serial.print("status key value in json response : "); Serial.println(statusJson);
        if (statusJson == 201)
        {
            preferences.begin("version", false);
            preferences.putFloat("firmVersion", devsbotFirmwareVersion);
            preferences.end();
            ESP.restart();
        }
    }
}

void Devsbot::socketIOConnection()
{
  //debugLogln("socketIOConnection begin");
  debugLogln("Devsbot connection initializing\n");
  socketIO.beginSSL(hostname,port,"/socket.io/?EIO=4");
  // socketIO.begin(hostname,port,"/socket.io/?EIO=4");
  //socketIO.begin("68.183.85.221",80,"/niraltek/socket.io/?EIO=4");
  //socketIO.beginSSL("energy.devsbot.com",443,"/socket.io/?EIO=4");
  //socketIO.beginSSL("sem-demo.devsbot.com",443,"/niraltek/socket.io/?EIO=4");
  //socketIO.beginSSL("sem-demo.devsbot.com",443,"/socket.io/?EIO=4");
  socketIO.onEvent(socketIOEvent);
  //debugLogln("socketIOConnection End");
}


void Devsbot::socketIOEvent(socketIOmessageType_t type, uint8_t * payload, size_t length)
{
  debugLogln("socketIOEvent begin");
  debugLogln("Devsbot connection status=> "+ String(type)+"\n");
  static String dbOutputPin;

  switch (type)
  {
    case sIOtype_DISCONNECT:  //49
      sIOConnectionStatus = type;
      debugLogln("Device disconnected with Devsbot API\n");
      dBot.deviceLog("Device disconnected with Devsbot API\n");
      dBot.sioDisconnect=1;
      break;

    case sIOtype_CONNECT:   // 48
      sIOConnectionStatus = type;
      debugLogln("Device connected with Devsbot API\n");
      dBot.deviceLog("Device connected with Devsbot API\n");
      socketIO.send(sIOtype_CONNECT, "/");
      dBot.sioDisconnectFlag=1;
      dBot.sioDisconnect=0;
      
      break;

    case sIOtype_EVENT:  //50
      {
        String dbPayloadContent = String((const char*)payload);
        dbPayloadContent.remove(0, 2);
        dbPayloadContent.remove((dbPayloadContent.length() - 2), 2);
        dbPayloadContent.replace("\\", "");

        DeserializationError error = deserializeJson(doc, dbPayloadContent);

        if (error)
        {
          debugLog(F("deserializeJson() failed: socketio"));
          debugLogln(error.f_str());
          return;
        }

        String dbMethod = doc["Method"];
        String dbPin = doc["Pin"];
        String dbPinmode = doc["Pinmode"];
        String dbPayload = doc["Payload"];

        if(doc.containsKey("Version"))
        {
          debugLogln("contains key of version");
          dBot.devsbotFirmwareVersion=doc["Version"];
        }

        debugLogln("Method=> "+ dbMethod+ "\n");
        debugLogln("Pin=> "+ dbPin+ "\n");
        debugLog("Payload=> ");debugLogln(dbPayload+"\n");
        

        if (dbMethod == "Digital")
        {
          if(dbPin != dbOutputPin)
          {
            pinMode(dbPin.toInt(), OUTPUT);
            dbOutputPin= dbPin;
          }
          digitalWrite(dbPin.toInt(), dbPayload.toInt());
          debugLogln("Digital OUTPUT\n");
        }

        else if (dbMethod == "Analog")
        {
          analogWrite(dbPin.toInt(), dbPayload.toInt());
          debugLogln("Analog OUTPUT\n");
        }

        else if(dbMethod == "OTAUpdate")
        {
          debugLogln("firmware update");
          dBot.deviceFirmwareUpdate();
        }

        else if (dbMethod == "Restart")
        {
          debugLogln("Device restart\n");
          dBot.deviceLog("Device restart\n");
          ESP.restart();
        }

      }
  }
  debugLogln("socketIOEvent End");
}


/*bool Devsbot:: checkServerConnection(uint16_t port) 
{
  WiFiClient clientServer;
  uint64_t checkServerStart=millis();
  while (!clientServer.connect(hostname,port)) 
  {
    if (millis() - checkServerStart > 10000) 
    { // 10 seconds timeout
      clientServer.stop();
      return 0;
    }
    delay(100); // Small delay to prevent overwhelming the server with connection attempts
  }
  clientServer.stop(); // Close the connection if it was successful
  return 1;
}*/


// bool Devsbot::checkServerConnection() 
// {
//   uint64_t checkServerStart = millis();

//   // Create the WiFiClient object dynamically to ensure control over memory usage.
//   WiFiClient* clientServer = new WiFiClient();
//   if (!clientServer) 
//   {
//     // Handle memory allocation failure
//     return 0;
//   }

//   while (!clientServer->connect(hostname, port)) 
//   {
//     if (millis() - checkServerStart > 10000) 
//     { 
//         // 10 seconds timeout
//         clientServer->stop();
//         delete clientServer; // Free heap memory
//         return 0;
//     }
//     delay(100); // Small delay to prevent overwhelming the server with connection attempts
//   }

//   clientServer->stop(); // Close the connection if it was successful
//   delete clientServer; // Free heap memory
//   return 1;
// }

bool Devsbot::checkServerConnection() 
{
  // Generic check not strictly needed if sendHttpRequest handles connectivity errors
  if(clientConnectivity == nullptr) return 0;
  return 1; 
}


// void Devsbot:: Loop()
// {
//   currentmillis=millis();

//   // 1. Check actual connectivity based on selected type (0=WiFi, 1=GPRS)
//   bool isOnline = false;
//   if (connectivityType == "0") { // WiFi
//     isOnline = (wifiStatus == 1);
//   } else if (connectivityType == "1") { // GPRS
//     isOnline = modem.isGprsConnected();
//   } else if (connectivityType == "2") { // Ethernet
//     //isOnline = ethernetConnection; 
//   }

//   // 2. If Online, perform tasks
//   if(isOnline)
//   {
//     if(card.tmrFlag==0)
//     {
//       devsbotStatus();
//       //socketIO.loop();
//       //devsbotAuthentication(); 
//     }
//   }
//   // 3. Reconnection Logic (ONLY runs if we are in WiFi mode)
//   // This fixes the crash where it tried to connect to WiFi with empty SSID while in GPRS mode
//   else if(wifiStatus==0 && connectivityType=="0" && SPIFFS.exists("/network_data.json") && millis()-previousmillis1>=(1000*60))
//   {
//     Serial.printf("***trying to connect with WIFI***\n");
//     uint64_t premillis1=millis();
    
//     if(cnfSsid.length() > 0) { // Extra safety check
//       while(wifiStatus!=1)
//       {
//         wifiConnectionChecking(cnfSsid,cnfPass);
//         if(storeDataToSd)
//           break;
//       }
//     }
    
//     vTaskDelay(pdMS_TO_TICKS(1000));
//     previousmillis1=currentmillis+(millis()-premillis1);
//   }
// }

// ============================================================================
// ADD NEW FUNCTION: Periodic signal monitoring in Loop()
// ============================================================================
// void Devsbot::Loop()
// {
//     static uint64_t lastSignalCheck = 0;
//     const uint64_t signalCheckInterval = 30000; // Check every 30 seconds
    
//     currentmillis = millis();
//     bool isOnline = false;

//     // 1. Check current network status
//     if (connectivityType == "0") {
//         isOnline = (wifiStatus == 1);
//     } else if (connectivityType == "1") {
//         isOnline = modem.isGprsConnected();
        
//         // *** NEW: Monitor signal quality periodically when GPRS is online ***
//         if (isOnline && (millis() - lastSignalCheck > signalCheckInterval)) {
//             lastSignalCheck = millis();
//             int signalQuality = modem.getSignalQuality();
//             Serial.print("[GPRS] Signal: "); 
//             Serial.print(signalQuality); 
//             Serial.println("/31");
            
//             // Warn if signal is degrading
//             if (signalQuality < 10) {
//                 Serial.println("[GPRS] WARNING: Signal weak! Connection may drop soon.");
//                 deviceLog("GPRS signal weak: " + String(signalQuality) + "/31");
//             }
//         }
//     }

//     // 2. If online, do normal tasks
//     if (isOnline)
//     {
//         if (lastGprsReconnectAttempt != 0) {
//             lastGprsReconnectAttempt = 0;
//         }

//         if (card.tmrFlag == 0)
//         {
//             devsbotStatus();
//         }
//     }
//     // 3. If offline, handle reconnection logic
//     else
//     {
//         // Invalidate client pointer when offline
//         if (clientConnectivity != nullptr && !isOnline) {
//             Serial.println("[NETWORK] Connection lost - invalidating client pointer");
//             clientConnectivity = nullptr;
//         }

//         // Handle WiFi Reconnection
//         if (connectivityType == "0" && SPIFFS.exists("/network_data.json") && 
//             millis() - previousmillis1 >= (1000 * 60))
//         {
//             Serial.printf("***WiFi connection lost. Attempting to reconnect...***\n");
//             //deviceLog("WiFi connection lost. Attempting reconnect.");
//             uint64_t premillis1 = millis();
            
//             if (cnfSsid.length() > 0) {
//                 while (wifiStatus != 1)
//                 {
//                     wifiConnectionChecking(cnfSsid, cnfPass);
//                     if (storeDataToSd) break;
//                 }
//             }
            
//             vTaskDelay(pdMS_TO_TICKS(1000));
//             previousmillis1 = currentmillis + (millis() - premillis1);
//         }
//         // Handle GPRS Reconnection
//         else if (connectivityType == "1")
//         {
//             if (lastGprsReconnectAttempt == 0) {
//                 Serial.printf("***GPRS connection lost. Will retry in %lu seconds...***\n", 
//                               gprsReconnectInterval / 1000);
//                 //deviceLog("GPRS connection lost. Scheduling reconnect.");
//                 lastGprsReconnectAttempt = millis();
//             }
            
//             if (millis() - lastGprsReconnectAttempt > gprsReconnectInterval)
//             {
//                 Serial.printf("***Attempting to reconnect GPRS...***\n");
//                 //deviceLog("Attempting to reconnect GPRS.");
//                 lastGprsReconnectAttempt = millis();
                
//                 bool reconnectSuccess = connectToNetwork();
                
//                 if (reconnectSuccess) {
//                     Serial.println("[GPRS] Reconnection successful!");
//                     deviceLog("GPRS reconnection successful.");
//                 } else {
//                     Serial.println("[GPRS] Reconnection failed. Will retry in 60s.");
//                     //deviceLog("GPRS reconnection failed.");
//                 }
//             }
//         }
//     }
// }


// void Devsbot::Loop()
// {
//     static uint64_t lastSignalCheck = 0;
//     const uint64_t signalCheckInterval = 30000; // Check every 30 seconds
    
//     currentmillis = millis();
//     bool isOnline = false;
//     bool wasOnline = false; // Track previous state

//     // 1. Check current network status
//     if (connectivityType == "0") {
//         isOnline = (wifiStatus == 1);
//     } else if (connectivityType == "1") {
//         // Store previous GPRS state before checking current state
//         wasOnline = (clientConnectivity != nullptr && modem.isGprsConnected());
//         isOnline = modem.isGprsConnected();
        
//         // *** NEW: Detect GPRS disconnect event ***
//         if (wasOnline && !isOnline) {
//             // GPRS just disconnected
//             gprsDisconnectCount++;
//             Serial.printf("[GPRS] Disconnect detected! Count: %d/%d in window\n", 
//                          gprsDisconnectCount, maxGprsDisconnects);
//             //deviceLog("GPRS disconnect #" + String(gprsDisconnectCount) + " detected");
            
//             // Initialize window on first disconnect
//             if (gprsDisconnectCount == 1) {
//                 gprsDisconnectWindowStart = millis();
//                 Serial.println("[GPRS] Starting 10-minute disconnect tracking window");
//             }
            
//             // Check if we've exceeded the threshold
//             if (gprsDisconnectCount >= maxGprsDisconnects) {
//                 uint64_t windowDuration = millis() - gprsDisconnectWindowStart;
//                 if (windowDuration <= gprsDisconnectWindow) {
//                     // Too many disconnects in 10 minutes - trigger restart
//                     Serial.println("\n================== CRITICAL ERROR ==================");
//                     Serial.printf("[GPRS] %d disconnections in %lu seconds!\n", 
//                                  gprsDisconnectCount, windowDuration / 1000);
//                     Serial.println("[GPRS] Threshold exceeded - initiating safe shutdown...");
//                     Serial.println("====================================================\n");
                    
//                     //deviceLog("CRITICAL: " + String(gprsDisconnectCount) + 
//                              //" GPRS disconnects in " + String(windowDuration/1000) + 
//                              //"s - Restarting ESP32");
                    
//                     // Graceful shutdown
//                     disconnectFromNetwork();
//                     delay(2000); // Allow log to be sent
                    
//                     Serial.println("[SYSTEM] Restarting ESP32 in 3 seconds...");
//                     delay(3000);
//                     ESP.restart();
//                 }
//             }
//         }
        
//         // *** NEW: Reset counter if window expired ***
//         if (gprsDisconnectCount > 0 && 
//             (millis() - gprsDisconnectWindowStart) > gprsDisconnectWindow) {
//             Serial.printf("[GPRS] 10-minute window expired. Resetting disconnect count from %d to 0\n", 
//                          gprsDisconnectCount);
//             gprsDisconnectCount = 0;
//             gprsDisconnectWindowStart = 0;
//         }
        
//         // *** Monitor signal quality periodically when GPRS is online ***
//         if (isOnline && (millis() - lastSignalCheck > signalCheckInterval)) {
//             lastSignalCheck = millis();
//             int signalQuality = modem.getSignalQuality();
//             Serial.print("[GPRS] Signal: "); 
//             Serial.print(signalQuality); 
//             Serial.println("/31");
            
//             // Warn if signal is degrading
//             if (signalQuality < 10) {
//                 Serial.println("[GPRS] WARNING: Signal weak! Connection may drop soon.");
//                 deviceLog("GPRS signal weak: " + String(signalQuality) + "/31");
//             }
//         }
//     }

//     // 2. If online, do normal tasks
//     if (isOnline)
//     {
//         // Reset reconnect timer when online
//         if (lastGprsReconnectAttempt != 0) {
//             lastGprsReconnectAttempt = 0;
//         }

//         if (card.tmrFlag == 0)
//         {
//             devsbotStatus();
//         }
//     }
//     // 3. If offline, handle reconnection logic
//     else
//     {
//         // Invalidate client pointer when offline
//         if (clientConnectivity != nullptr && !isOnline) {
//             Serial.println("[NETWORK] Connection lost - invalidating client pointer");
//             clientConnectivity = nullptr;
//         }

//         // Handle WiFi Reconnection
//         if (connectivityType == "0" && SPIFFS.exists("/network_data.json") && 
//             millis() - previousmillis1 >= (1000 * 60))
//         {
//             Serial.printf("***WiFi connection lost. Attempting to reconnect...***\n");
//             uint64_t premillis1 = millis();
            
//             if (cnfSsid.length() > 0) {
//                 while (wifiStatus != 1)
//                 {
//                     wifiConnectionChecking(cnfSsid, cnfPass);
//                     if (storeDataToSd) break;
//                 }
//             }
            
//             vTaskDelay(pdMS_TO_TICKS(1000));
//             previousmillis1 = currentmillis + (millis() - premillis1);
//         }
//         // Handle GPRS Reconnection
//         else if (connectivityType == "1")
//         {
//             if (lastGprsReconnectAttempt == 0) {
//                 Serial.printf("***GPRS connection lost. Will retry in %lu seconds...***\n", 
//                               gprsReconnectInterval / 1000);
//                 lastGprsReconnectAttempt = millis();
//             }
            
//             if (millis() - lastGprsReconnectAttempt > gprsReconnectInterval)
//             {
//                 Serial.printf("***Attempting to reconnect GPRS...***\n");
//                 lastGprsReconnectAttempt = millis();
                
//                 bool reconnectSuccess = connectToNetwork();
                
//                 if (reconnectSuccess) {
//                     Serial.println("[GPRS] Reconnection successful!");
//                     //deviceLog("GPRS reconnection successful.");
//                 } else {
//                     Serial.println("[GPRS] Reconnection failed. Will retry in 60s.");
//                 }
//             }
//         }
//     }
// }


void Devsbot::Loop()
{
    static uint64_t lastSignalCheck = 0;
    const uint64_t signalCheckInterval = 30000; // Check every 30 seconds
    
    currentmillis = millis();
    bool isOnline = false;
    bool wasOnline = false; // Track previous state

    // 1. Check current network status
    if (connectivityType == "0") {
        isOnline = (wifiStatus == 1);
    } else if (connectivityType == "1") {
        // Store previous GPRS state before checking current state
        wasOnline = (clientConnectivity != nullptr && modem.isGprsConnected());
        isOnline = modem.isGprsConnected();
        
        // *** DETECT SSL FAILURE PATTERN (even when GPRS is "connected") ***
        // If GPRS shows connected but we had recent SSL failures, treat as unstable
        static uint8_t consecutiveSslFailures = 0;
        static uint64_t lastSslFailureTime = 0;
        
        // This will be set by sendHttpRequest when it detects SSL errors
        //extern uint8_t recentSslFailureFlag; // You'll add this global variable
        
        if (recentSslFailureFlag && isOnline) {
            consecutiveSslFailures++;
            lastSslFailureTime = millis();
            recentSslFailureFlag = 0; // Reset flag
            
            Serial.printf("[GPRS] SSL failure detected! Count: %d (GPRS layer still connected)\n", 
                         consecutiveSslFailures);
            
            // If 3+ consecutive SSL failures within 2 minutes, force disconnect
            if (consecutiveSslFailures >= 3) {
                Serial.println("[GPRS] Multiple SSL failures detected - forcing disconnect/reconnect");
                deviceLog("SSL instability detected - forcing GPRS reconnect");
                modem.gprsDisconnect();
                delay(1000);
                consecutiveSslFailures = 0;
                isOnline = false; // Force reconnection logic
            }
        }
        
        // Reset SSL failure counter if connection has been stable for 2 minutes
        if (consecutiveSslFailures > 0 && (millis() - lastSslFailureTime > 120000)) {
            Serial.printf("[GPRS] SSL connection stable for 2 min - resetting failure count from %d\n", 
                         consecutiveSslFailures);
            consecutiveSslFailures = 0;
        }
        
        // *** NEW: Detect GPRS disconnect event ***
        if (wasOnline && !isOnline) {
            // GPRS just disconnected
            gprsDisconnectCount++;
            Serial.printf("[GPRS] Disconnect detected! Count: %d/%d in window\n", 
                         gprsDisconnectCount, maxGprsDisconnects);
            deviceLog("GPRS disconnect #" + String(gprsDisconnectCount) + " detected");
            
            // Initialize window on first disconnect
            if (gprsDisconnectCount == 1) {
                gprsDisconnectWindowStart = millis();
                Serial.println("[GPRS] Starting 10-minute disconnect tracking window");
            }
            
            // Check if we've exceeded the threshold
            if (gprsDisconnectCount >= maxGprsDisconnects) {
                uint64_t windowDuration = millis() - gprsDisconnectWindowStart;
                if (windowDuration <= gprsDisconnectWindow) {
                    // Too many disconnects in 10 minutes - trigger restart
                    Serial.println("\n================== CRITICAL ERROR ==================");
                    Serial.printf("[GPRS] %d disconnections in %lu seconds!\n", 
                                 gprsDisconnectCount, windowDuration / 1000);
                    Serial.println("[GPRS] Threshold exceeded - initiating safe shutdown...");
                    Serial.println("====================================================\n");
                    
                    deviceLog("CRITICAL: " + String(gprsDisconnectCount) + 
                             " GPRS disconnects in " + String(windowDuration/1000) + 
                             "s - Restarting ESP32");
                    
                    // Graceful shutdown
                    disconnectFromNetwork();
                    delay(2000); // Allow log to be sent
                    
                    Serial.println("[SYSTEM] Restarting ESP32 in 3 seconds...");
                    delay(3000);
                    ESP.restart();
                }
            }
        }
        
        // *** NEW: Reset counter if window expired ***
        if (gprsDisconnectCount > 0 && 
            (millis() - gprsDisconnectWindowStart) > gprsDisconnectWindow) {
            Serial.printf("[GPRS] 10-minute window expired. Resetting disconnect count from %d to 0\n", 
                         gprsDisconnectCount);
            gprsDisconnectCount = 0;
            gprsDisconnectWindowStart = 0;
        }
        
        // *** Monitor signal quality periodically when GPRS is online ***
        if (isOnline && (millis() - lastSignalCheck > signalCheckInterval)) {
            lastSignalCheck = millis();
            int signalQuality = modem.getSignalQuality();
            Serial.print("[GPRS] Signal: "); 
            Serial.print(signalQuality); 
            Serial.println("/31");
            
            // Warn if signal is degrading
            if (signalQuality < 10) {
                Serial.println("[GPRS] WARNING: Signal weak! Connection may drop soon.");
                deviceLog("GPRS signal weak: " + String(signalQuality) + "/31");
            }
        }
    }

    // 2. If online, do normal tasks
    if (isOnline)
    {
        // Reset reconnect timer when online
        if (lastGprsReconnectAttempt != 0) {
            lastGprsReconnectAttempt = 0;
        }

        if (card.tmrFlag == 0)
        {
            devsbotStatus();
        }
    }
    // 3. If offline, handle reconnection logic
    else
    {
        // Invalidate client pointer when offline
        if (clientConnectivity != nullptr && !isOnline) {
            Serial.println("[NETWORK] Connection lost - invalidating client pointer");
            clientConnectivity = nullptr;
        }

        // Handle WiFi Reconnection
        if (connectivityType == "0" && SPIFFS.exists("/network_data.json") && 
            millis() - previousmillis1 >= (1000 * 60))
        {
            Serial.printf("***WiFi connection lost. Attempting to reconnect...***\n");
            uint64_t premillis1 = millis();
            
            if (cnfSsid.length() > 0) {
                while (wifiStatus != 1)
                {
                    wifiConnectionChecking(cnfSsid, cnfPass);
                    if (storeDataToSd) break;
                }
            }
            
            vTaskDelay(pdMS_TO_TICKS(1000));
            previousmillis1 = currentmillis + (millis() - premillis1);
        }
        // Handle GPRS Reconnection
        else if (connectivityType == "1")
        {
            if (lastGprsReconnectAttempt == 0) {
                Serial.printf("***GPRS connection lost. Will retry in %lu seconds...***\n", 
                              gprsReconnectInterval / 1000);
                lastGprsReconnectAttempt = millis();
            }
            
            if (millis() - lastGprsReconnectAttempt > gprsReconnectInterval)
            {
                Serial.printf("***Attempting to reconnect GPRS...***\n");
                lastGprsReconnectAttempt = millis();
                
                bool reconnectSuccess = connectToNetwork();
                
                if (reconnectSuccess) {
                    Serial.println("[GPRS] Reconnection successful!");
                    //deviceLog("GPRS reconnection successful.");
                } else {
                    Serial.println("[GPRS] Reconnection failed. Will retry in 60s.");
                }
            }
        }
    }
}









/*!
 *    @brief Device verification to establish connection and initiate communication between device and devsbot app
*/
void Devsbot:: devsbotAuthentication()
{
  //debugLogln("devsbotAuthentication begin");
  uint64_t dbNow = millis();

  if (dbNow - dbMessageTimestamp > 2000)
  { 
    dbMessageTimestamp = dbNow;


    debugLogln("Device firmware version=> "+ String(deviceFirmwareVersion,1)+ "\n");
  
    
    JsonArray array = doc.to<JsonArray>();

    array.add("joinchannel");

    JsonObject param1 = array.createNestedObject();
    //param1["devicelink"] = devsbotAuthToken;
    param1["clusterid"] = devsbotAuthToken;
    String dbInitalAuthentication;
    serializeJson(doc, dbInitalAuthentication);

    debugLogln("Device authentication data=> "+ dbInitalAuthentication+ "\n");
    bool tempConnectivity=checkServerConnection();
    debugLog("checkInternetConnectivity : ");debugLogln(tempConnectivity);
    if(tempConnectivity==1)
    {
      if(socketIO.sendEVENT(dbInitalAuthentication))
      {
        debugLogln("dbInitalAuthentication was success");
      }
      else
      {
        debugLogln("dbInitalAuthentication was failed");
      }
    }
    else
    {
      debugLogln("devsbotAuthentication response code is -1\n");
      // if(wifiStatus==0)//internet connection is lost
        // reconnectingToWifi();
    }
 }
  //debugLogln("devsbotAuthentication End\n");

}

/*for testing purpose */
/*bool Devsbot::slaveIdAPI()
{

  Serial.printf("testing a return 0 value from a slave\n");

  return 0 ;

}*/

/*bool Devsbot::slaveIdAPI()
{
  uint8_t slaveprovisionCnt=0;
  String slaveProvisionAPI = slaveidURL + "?gateway_api_Id=" + String(devsbotAuthToken); //may be here it will take it as null
  int slaveApiResponseCode;
   while(1)
    {
      http.begin(slaveProvisionAPI);
      http.addHeader("Authorization", "Bearer " + jwtToken); // Add JWT token
      slaveApiResponseCode=http.GET();
      delay(100);
      if(slaveApiResponseCode!=200)
      {
        slaveprovisionCnt++;
        debugLog("slaveidApi response code : ");debugLogln(slaveApiResponseCode);
        http.end();
        delay(2000);

        if(wifiStatus==0)
          reconnectingToWifi();
        
        if(slaveprovisionCnt==apiHitCnt)
        {
          debugLogln("fail to get a slaveid data ");
          deviceLog("fail to get a slaveid data ");
          http.end();
          return 0;
        }
      }
      else if(slaveApiResponseCode==200)
      {
        break;
      }
      delay(100);
    }

    String slaveIdResponse =http.getString();
    Serial.print("slaveId api response : ");Serial.println(slaveIdResponse);
    http.end();

    DeserializationError error = deserializeJson(doc, slaveIdResponse);
    
    numSlave =doc["slave_count"].as<int>();

    Serial.print("number of slave : "); Serial.println(numSlave);

    JsonArray jsonslaveid = doc["slave_id"];

    for (uint8_t i = 0; i < jsonslaveid.size(); i++) 
    {
      slaveIdArray[i] = jsonslaveid[i]; // Assuming values are within the byte range (0-255)
      Serial.println(slaveIdArray[i]); // Printing the values to the serial monitor
    }

    return 1;

}*/

/*!
 *    @brief The device will send the live status to the devsbot app and get the widget version from the devsbot app server
*/
// ============================================================================
// ENHANCED: devsbotStatus() - Include signal quality in status reports
// ============================================================================
void Devsbot::devsbotStatus()
{
  uint64_t devsbotStatus_now = millis();

  if ((devsbotStatus_now - devsbotStatus_Time > (heartBeatInterval * 1000)) || (aliveState == true))
  {
    aliveState = false;
    int8_t signalStrength = 0;
    
    if (connectivityType == "0") {
        signalStrength = WiFi.RSSI();
    } else if (connectivityType == "1") {
        signalStrength = modem.getSignalQuality(); // Returns 0-31 for GPRS
    }

    String devsbotAliveData = "device_auth_token=" + devsbotAuthToken + 
                              "&status_Id=1&wifi=" + String(signalStrength);
    
    devsbotStatus_Time = devsbotStatus_now;
    //debugLogln(devsbotAliveData);
    debugLogln("AliveStatus Api post requested to Server\n");
    
    if (httpMethodTaken == 0 && card.tmrFlag == 0)
    {
        String statusResponse = sendHttpRequest(
            clientConnectivity,
            devsbotDeviceStatusURL,
            devsbotAliveData,
            "POST",
            "application/x-www-form-urlencoded",
            "devsbotStatus_Alive"
        );
     
        debugLogln("Device alive status API data=> " + statusResponse + "\n");

        if (statusResponse.startsWith("{"))
        {
            DeserializationError error = deserializeJson(doc, statusResponse);
            if (!error)
            {
                int statusJson = doc["status"].as<int>();
                Serial.print("status key value in json response : "); Serial.println(statusJson);
                
                if (statusJson == 201)
                {
                    devsbotFirmwareVersion = doc["device_version"].as<float>();
                    debugLogln("devsbotFirmwareVersion=> " + String(devsbotFirmwareVersion) + "\n");
                    SendDataToServer = doc["active"];
                    debugLogln("SendData to server=> " + String(SendDataToServer) + "\n");

                    JsonArray jsonConfigArray = doc["config"];
                    for (int i = 0; i < jsonConfigArray.size(); i++) 
                    {
                        configArray[i] = jsonConfigArray[i];
                    }
                    widgetUpdate();
                }
                else
                {
                    debugLogln("device authtoken : " + String(devsbotAuthToken) + 
                              " device status API response : " + String(statusResponse) + "\n");
                    //deviceLog("device status API response : " + statusResponse + "\n");
                    debugLogln("status key value in json response is not equal to 201\n");
                    //deviceLog("status key value in json response is not equal to 201 and response status : " + 
                             //String(statusJson));
                    //deviceLog("device authtoken : " + devsbotAuthToken + "\n");
                    delay(100);
                }
            }
            else
            {
                debugLog(F("deserializeJson() failed: devsbotstatus"));
                debugLogln(error.f_str());
                return;
            }
        }
        else
        {
            debugLogln("aliveStatus api responsecode: " + statusResponse);
            //deviceLog("aliveStatus api responsecode: " + statusResponse);
        }
    }
    else
    {
        Serial.printf("http function is already busy\n");
    }
  }
}

void Devsbot:: widgetUpdate()
{
 // debugLogln("widgetUpdate begin");
  if(devsbotFirmwareVersion!=deviceFirmwareVersion)
  {
    deviceLog("devicefirmware: " + String(deviceFirmwareVersion) + "devsbotfirmware: " + String(devsbotFirmwareVersion) + "version is not same" );
    debugLogln("devicefirmware and devsbotfirmware version is not same");
    deviceFirmwareUpdate();
  }

  for(uint8_t i=0 ;i<(sizeof(configArray)/sizeof(configArray[0]));i++)
  {
    if(configArray[i]==1)
    {
      switch(i)
      {
        case 0 : 
          deviceLog("widget flag got changed from 0->1");
          if(widgetAPI())
          {
            widgetPinInitialize();
            (acknowldgeApi(i))?configArray[i]=0:configArray[i]=1;
          }
          else
            configArray[i]=1;
          break;

        case 1:
          deviceLog("meterAddressInit flag got changed from 0->1");
          if(meterAddressInit())
          {
            meterAddressData();
            (acknowldgeApi(i))?configArray[i]=0:configArray[i]=1;
          }
          else
            configArray[i]=1;
          break;

        case 2:
          deviceLog("deviceProvision flag got changed from 0->1");
          devicePreProvisionData();
          if(deviceProvision())
          {
            deviceProvisionData();
            (acknowldgeApi(i))?configArray[i]=0:configArray[i]=1;
            
            // Check for changes in WiFi or APN settings
            if((devsbotSsid != "") && ((deviceconnectivity != devsbotconnectivity) || (preSsid != devsbotSsid) || (prePassword != devsbotPassword) || (deviceGprsApn != devsbotGprsApn)))
            {
               deviceLog("wifi ssid, password or APN changed form a webzone");
               // FIXED: Added devsbotGprsApn to the arguments
               saveNetworkData(devsbotSsid, devsbotPassword, devsbotGprsApn, String(devsbotconnectivity));
            }
          }
          else
            configArray[i]=1;
          break;
      }
    }
  }
}

bool Devsbot::acknowldgeApi(uint8_t value)
{
    String ackAPI = "gateway_api_Id=" + devsbotAuthToken + "&config_type=" + String(value);
    debugLogln("acknowldgeApi post requested to Server\n");

    String ackResponse = sendHttpRequest(
        clientConnectivity,
        reverseURL,
        ackAPI,
        "POST",
        "application/x-www-form-urlencoded",
        "acknowldgeApi_Config" // callerName
    );

    debugLog("ackResponse : "); debugLogln(ackResponse);
    if (ackResponse.startsWith("{"))
        return true;
    else
        return false;
}


bool Devsbot::meterAddressInit()
{
    Serial.printf("meter Address Init api\n");
    String meterInitAPI = meterAddressURL + "?gateway_api_Id=" + String(devsbotAuthToken);
    debugLogln("meterInit Api  request to server => " + meterInitAPI + "\n");

    String meterAddResponse = sendHttpRequest(
        clientConnectivity,
        meterInitAPI,
        "", // No payload for GET
        "GET",
        "application/x-www-form-urlencoded",
        "meterAddressInit_Config" // callerName
    );

    if (meterAddResponse.startsWith("{"))
    {
        File file = SPIFFS.open("/meter_Address.json", "w");
        if (!file)
        {
            Serial.println("Failed to open meter_Address file for writing");
            return false;
        }
        file.print(meterAddResponse);
        file.close();
        return true;
    }
    else
    {
        debugLogln("meteraddr api responsecode: " + meterAddResponse);
        deviceLog("meteraddr api responsecode: " + meterAddResponse);
        return false;
    }
}

void Devsbot::meterAddressData()
{
    Serial.printf("meter Address data\n");
    String addressData="";
    File file = SPIFFS.open("/meter_Address.json", "r");

    if (!file) 
    {
      Serial.println("Failed to open meter_Address file for reading");
      if(!notConnetedtoNetwork)
        deviceLog("Failed to open meter_Address file for reading");
      return;
    }

    while (file.available())
    {
      addressData= file.readStringUntil('\n');
    }    
    file.close();

    Serial.print("address data : ");Serial.println(addressData);
    DeserializationError error = deserializeJson(doc,addressData);

    if (error)
    {
      debugLog(F("deserializeJson() failed: meterAddressData"));debugLogln(error.f_str());
      if(!notConnetedtoNetwork)
        deviceLog("deserializeJson() failed: meterAddressData" + String(error.f_str()));
      return;
    }

    

    int statusMtrAdd = doc["status"].as<int>();
    
    if(statusMtrAdd == 200)
    {
      JsonArray jsonslaveid = doc["slave_id"];

      for (uint8_t i = 0; i < jsonslaveid.size(); i++) 
      {
        slaveIdArray[i] = jsonslaveid[i]; // Assuming values are within the byte range (0-255)
        Serial.println(slaveIdArray[i]); // Printing the values to the serial monitor
      }

      numSlave=jsonslaveid.size();
      Serial.print("no of slaves : ");Serial.println(numSlave);


      JsonArray conf = doc["conf"];
      int i;
      byte objIndex=0;
      for (JsonObject item : conf) 
      {
        Serial.print("objindex : ");Serial.println(objIndex);
        JsonArray mtrAdd = item["address"];
        JsonArray regLen= item["offset"];
        JsonArray pins=item["pin"];
        JsonArray type=item["datatype"];
        JsonArray rybVal=item["params"];
        JsonArray typeOfReg=item["holding_register"];
        JsonArray endianess=item["endianness"];
        JsonArray arrProgram=item["program"];


        energy.baudRate=item["baudrate"].as<unsigned long>();
        const char *tempch=item["parity"];
        if(tempch!=NULL)
        {
          energy.parityStopbit=strtoul(tempch,NULL,16);
          Serial.print("parity and stop bit : " );Serial.println(energy.parityStopbit);
          if(objIndex==0) //need to call only once
            energy.serialInit();
        }

        // mtrparam[objIndex].regType=item["holding_register"];
        // mtrparam[objIndex].endian=item["endianness"];
        mtrparam[objIndex].size=mtrAdd.size();
        mtrparam[objIndex].sizevPins=pins.size();

        Serial.print("size of vpins : ");Serial.println(pins.size());
        Serial.print("size of rybVal : ");Serial.println(rybVal.size());
        Serial.print("no of address : ");Serial.println(mtrAdd.size());
        Serial.print("no of data type : ");Serial.println(type.size());

        for(i=0;i<type.size();i++)
        {
          mtrparam[objIndex].dataType[i]=type[i];
          Serial.print("data type : ");Serial.println(mtrparam[objIndex].dataType[i]);
        }

        for (i = 0; i < mtrAdd.size(); i++) 
        {
          mtrparam[objIndex].noRegToRead[i]=regLen[i];
          mtrparam[objIndex].regAddr[i] = mtrAdd[i]; // Assuming values are within the byte range (0-255)
          mtrparam[objIndex].regType[i] = typeOfReg[i];
          mtrparam[objIndex].endian[i] = endianess[i];
          mtrparam[objIndex].operation[i]=arrProgram[i];
          //Serial.println(energy.regAddr[i]); // Printing the values to the serial monitor
          Serial.print("regAdd : ");Serial.println( mtrparam[objIndex].regAddr[i]);
          Serial.print("noRegToRead : ");Serial.println( mtrparam[objIndex].noRegToRead[i]);
          Serial.print("RegType : ");Serial.println( mtrparam[objIndex].regType[i]);
          Serial.print("endianess : ");Serial.println( mtrparam[objIndex].endian[i]);
          Serial.print("operation : ");Serial.println( mtrparam[objIndex].operation[i]);

        }

        for (i = 0; i <pins.size(); i++) 
        {
          const char* ptrpin = pins[i];
          mtrparam[objIndex].vPins[i]= strdup(ptrpin);
          mtrparam[objIndex].noParam[i]  =rybVal[i];
          Serial.print("vpins : ");Serial.println(mtrparam[objIndex].vPins[i]);
          Serial.print("noofparams : ");Serial.println(mtrparam[objIndex].noParam[i]);
        }
        objIndex++;
        Serial.print("obj index at last :");Serial.println(objIndex);
        Serial.println();
      }
    }
    else
    {
      if(!notConnetedtoNetwork)
        deviceLog("meterAddrdata status key is not 200");
    }

    if(!notConnetedtoNetwork)
      //deviceLog("meterAddrdata config successfully status key: " + String(statusMtrAdd));

    Serial.printf("meter Address data end\n");
}





/*void Devsbot::sensorInput()
{
  //debugLogln("sensorInput begin");

  // if (deviceWidgetVersion == devsbotWidgetVersion)
  // {
    if(digitalInputPin != NULL)
    {
      debugLogln("Digital Sensor Pins=> "+ digitalInputPin+"\n");

      char dataPin[digitalInputPin.length() + 1];
      digitalInputPin.toCharArray(dataPin, digitalInputPin.length() + 1);
      const char* digitalSensorInput = strtok(dataPin, ",");

      while (digitalSensorInput != NULL)
      {
        String digitalPin= String(digitalSensorInput);
        jsonInputSend("digitalinput", digitalPin, String(digitalRead(digitalPin.toInt())));
        //debugLogln("Digital Input data=> "+ String(digitalRead(digitalPin.toInt())));
        digitalSensorInput = strtok(NULL, ",");
      }
    }

    if(digitalInputPullupPin != NULL)
    {
      debugLogln("Digital Pullup Sensor Pins=> "+ digitalInputPullupPin+"\n");

      char dataPin[digitalInputPullupPin.length() + 1];
      digitalInputPullupPin.toCharArray(dataPin, digitalInputPullupPin.length() + 1);
      const char* digitalSensorInputPullup = strtok(dataPin, ",");

      while (digitalSensorInputPullup != NULL)
      {
        String digitalPullupPin= String(digitalSensorInputPullup);
        jsonInputSend("digitalinput", digitalPullupPin, String(digitalRead(digitalPullupPin.toInt())));
        //debugLogln("Digital Input Pullup data=> "+ String(digitalRead(digitalPullupPin.toInt())));
        digitalSensorInputPullup = strtok(NULL, ",");
      }   
    }

    if(analogInputPin != NULL)
    {
      debugLogln("Analog Sensor Pins=> "+ analogInputPin+"\n");

      char dataPin[analogInputPin.length() + 1];
      analogInputPin.toCharArray(dataPin, analogInputPin.length() + 1);
      const char* analogSensorInput = strtok(dataPin, ",");

      while (analogSensorInput != NULL)
      {
        String analogPin= String(analogSensorInput);
        jsonInputSend("analoginput", analogPin, String(analogRead(analogPin.toInt())));
        //debugLogln("Analog Input data=> "+ String(analogRead(analogPin.toInt())));
        analogSensorInput = strtok(NULL, ",");
      }  
    }
  //}
  delay(100);
 // debugLogln("sensorInput End\n");
}*/


/*!
 * @brief Send custom sensor data and other required data to devsbot server for monitoring purpose
 * @param dbVirtualPin, A widget's virtual pin is required to send data to the devsbot server
 * @param dbVirtualData, Device tracking integer data is sent to the devsbot app and displayed in a widget on the dashboard
*/
/*void Devsbot::sendVirtualWrite(byte dbVirtualPin, int dbVirtualData) // only send numerical value in virtualpin and send data in virtualData.
{
  jsonInputSend("virtualinput", ("V" + String(dbVirtualPin)), String(dbVirtualData));
}*/

/*!
 * @brief Send custom sensor data and other required data to devsbot server for monitoring purpose
 * @param dbVirtualPin, A widget's virtual pin is required to send data to the devsbot server
 * @param dbVirtualData, Device tracking string data is sent to the devsbot app and displayed in a widget on the dashboard
*/
/*void Devsbot::sendVirtualWrite(byte dbVirtualPin, String dbVirtualData) // only send numerical value in virtualpin and send data in virtualData.
{
  jsonInputSend("virtualinput", ("V" + String(dbVirtualPin)), dbVirtualData);
}*/

// void Devsbot::sentEnergyMeterData(String EnergyString)
// {
//   jsonInputSend("MeterJsonData",EnergyString);  //meterjsondata is event handler 
// }


bool Devsbot::sentEnergyMeterData(String &EnergyString)
{
    httpMethodTaken = 1; // Set flag immediately
    uint32_t retVal = 0;
    debugLogln("sentEnergyMeterData begin");
    String meterString = "device_auth_token=" + devsbotAuthToken + "&device_value=" + EnergyString;
    debugLogln("energymeterdata Api post requested to Server\n");

    String meterResponse = sendHttpRequest(
        clientConnectivity,
        energymeterJsonURL,
        meterString,
        "POST",
        "application/x-www-form-urlencoded",
        "sentEnergyMeterData_Batch" // ** CRITICAL: "_Batch" name disables retries **
    );

    debugLog("meterResponse : "); debugLogln(meterResponse);

    if (meterResponse.startsWith("{"))
    {
        DeserializationError error = deserializeJson(doc, meterResponse);
        if (error)
        {
            Serial.print("Input JSON deserialization failed: ");
            Serial.println(error.c_str());
        }
        else
        {
            retVal = doc["status"].as<int>();
        }
    }
    
    // httpMethodTaken = 0; // This is now handled inside sendHttpRequest
    debugLogln("sentEnergyMeterData End");

    if (retVal == 201)
        return true;
    else
        return false;
}


/*!
 *    @brief Here device will send information about input method, input pin number and tracking data to the devsbot server
 *    @param dbInputMethod, The input type is useful for identifying which data came from the device to the devsbot server
 *    @param dbInputPin, The input pin description is useful to match the widget pin description on the dashboard in the devsbot app
 *    @param dbDeviceValue, The tracking data will be sent to the devsbot server and will view the data on the dashboard
*/
void Devsbot::jsonInputSend(String dbInputMethod, String dbInputPin, String dbDeviceValue)
{
  String devsbotInput;
  JsonArray array1 = doc.to<JsonArray>();

  array1.add(dbInputMethod);
  JsonObject param2 = array1.createNestedObject();

  param2["devicelink"] = devsbotAuthToken;
  param2["input_pin"] = dbInputPin;
  param2["device_value"] = dbDeviceValue;

  serializeJson(doc, devsbotInput);
  debugLogln(devsbotInput+"\n");

  socketIO.sendEVENT(devsbotInput);
}

void Devsbot::jsonInputSend(String MeterJsonData,String Energyjson )
{
  String jsonString;
  JsonArray array1 = doc.to<JsonArray>();

  array1.add(MeterJsonData);
  JsonObject param2 = array1.createNestedObject();

  param2["devicelink"] = devsbotAuthToken;
  param2["device_value"] = Energyjson;

  serializeJson(doc, jsonString);
  debugLogln(jsonString+"\n");

  socketIO.sendEVENT(jsonString);
  debugLogln(" Energymeter data sent successfully ");
}




/*!
 *    @brief The device logs data to the server to know what is happening with the device while it is running
 *    @param dbDeviceLogData, It contains information about the operational information of the device while the device is running
*/

void Devsbot::deviceLog(String dbDeviceLogData)
{
    String deviceLogapiResponse;
    String devsbotData = "gateway_api_Id=" + devsbotAuthToken + "&device_log=" + dbDeviceLogData;
    debugLogln("DeviceLog Api post requested to Server\n");

    if (httpMethodTaken == 0)
    {
        deviceLogapiResponse = sendHttpRequest(
            clientConnectivity,
            devsbotDeviceLogURL,
            devsbotData,
            "POST",
            "application/x-www-form-urlencoded",
            "deviceLog_Util" // callerName
        );

        debugLog("deviceLogapiResponse : "); debugLogln(deviceLogapiResponse);
    }
    else
    {
        Serial.printf("http function is already busy \n");
    }
}






void Devsbot::deviceContinue()
{
  if(card.tmrFlag==0)
  {
    socketIO.loop();
    devsbotStatus();
  }
}



/*!
 *    @brief Custom devsbot delay function to maintain stable connection between devsbot server and device
*/
void Devsbot::devsbotDelay(uint64_t dbMilliSeconds)
{
  uint64_t dbPauseNow = millis();
  uint64_t dbPauseDelay = dbPauseNow + dbMilliSeconds;
  while (dbPauseNow <= dbPauseDelay)
  {
    dbPauseNow = millis();
    socketIO.loop();
    devsbotStatus();
  }
}

Devsbot dBot;
