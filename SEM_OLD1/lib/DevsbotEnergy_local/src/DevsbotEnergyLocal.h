#ifndef DEVSBOTENERGYLOCAL_H
#define DEVSBOTENERGYLOCAL_H

// --- GSM CONFIGURATION ---
#define TINY_GSM_MODEM_SIM7600  // SIM7600 / A7672
#define SerialAT Serial1
#define TINY_GSM_RX_BUFFER   1024
#define TINY_GSM_USE_GPRS true
#define RXD1 27    // GSM RX
#define TXD1 26    // GSM TX
#define powerPin 4 // GSM Power Key

#include <Arduino.h>
#include <Preferences.h>

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266httpUpdate.h>
#include "FS.h"
#elif defined(ESP32)
#include <WiFi.h>
#include <Update.h>
#include "SPIFFS.h"
#endif

#include <freertos/FreeRTOS.h>
#include <freertos/timers.h>
#include <freertos/semphr.h>

#include <WiFiClientSecure.h>
#include <WebSocketsClient.h>
#include <SocketIOclient.h>
#include <ArduinoJson.h>
#include <readmodbusdata.h>
#include <meterparams.h>
#include <sdcard.h>
#include <ESPAsyncWebServer.h>

// --- GSM & HTTP LIBRARIES ---
#include <TinyGSM.h>
#include <SSLClient.h>
#include <ArduinoHttpClient.h>

extern TaskHandle_t sdCardTaskHandle;
extern TaskHandle_t dataTaskHandle;
extern TaskHandle_t TaskHandle_PostData_Start_S1;
extern SemaphoreHandle_t xHttpMutex;

class Devsbot
{
  public:
          const float defaultFirmwareVersion=1.0; 
          const bool defaultCheckVal=0;
          float deviceFirmwareVersion;
          float devsbotFirmwareVersion;

          String devicePassword= "";
          String deviceSsid= "";
          
          // GSM Specific Variables
          String deviceGprsApn= "";
          String devsbotGprsApn= "";

          const char* userSsid= NULL;
          const char* userPassword= NULL;

          byte apiHitCnt=3;
          
          void begin();
          void begin(const char* authToken); 
          void wifiBegin(const char* ssid, const char* password);
          void Loop();
          void sendVirtualWrite(byte dbVirtualPin, int dbVirtualData);
          void sendVirtualWrite(byte dbVirtualPin, String dbVirtualData);
          void devsbotDelay(uint64_t dbMilliSeconds);
          bool sentEnergyMeterData(String &EnergyString);
          void deviceLog(String dbDeviceLogData);

          bool instantaneousReading; 
          int completeJsonReading=60;
          uint8_t numSlave; 
          byte slaveIdArray[32];
          void deviceContinue();
          void wifiAfterProvision();
          void RWToEEPROM(const char* authToken);
          void ReadOnlyEEPROM();
          
          // Modified to use Client* for Generic Connection check
          bool checkServerConnection(); 
          
          void reconnectingToWifi();
          void WiFiEvent(WiFiEvent_t event);
          void EEPROMfirmwareVersion();
          bool acknowldgeApi(uint8_t value);
          bool meterAddressInit();
          void meterAddressData();
          
    // UPDATED: sendHttpRequest with new parameters for robustness
    String sendHttpRequest(Client *client, String endpoint, String payload, const char *method, const char* contentType, const char* callerName);

    // NEW: Separate function for OTA updates
    String performOTAUpdate(Client *client, String endpoint, const char* callerName);
  
  
          bool wifiStatus=0;
          bool poorWifi=0;
          bool sioDisconnect=1;
          bool sioDisconnectFlag=1;
          uint64_t sioDisconnectStart=0;
          uint8_t mtrMake=0;

          uint64_t calPreTime=0;
          volatile bool httpMethodTaken=0;
          bool meterAddInSpiff=0;
          bool SendDataToServer=1;

          // Network Configuration
          String cnfSsid="";
          String cnfPass="";
          
          bool ApNetworkFlag=0;
          bool notConnetedtoNetwork=0;
          bool storeDataToSd=0;
          
          // Updated saveNetworkData to include APN
          void saveNetworkData(String ssid, String password, String apn, String type);
          
          bool getNetworkDetails();
          bool readNetworkData();
          bool connectToNetwork();
          void disconnectFromNetwork();
          void wifiConnectionChecking(String ssid,String passwrd);
          static void handleProvision(AsyncWebServerRequest *request);
          bool postDataToServer(uint8_t slaveid,uint8_t virtualpin,bool Status);

          // GSM Functions
          bool check4Gmodule(String apn);

          uint64_t previousmillis1=0;
          uint64_t currentmillis=0;

          bool maduraSteelOn=0;

          // Pointer to the active client (WiFiClient or TinyGsmClient)
          Client *clientConnectivity = nullptr;

         // --- ADD THESE TWO LINES ---
        uint64_t lastGprsReconnectAttempt = 0;
        const uint64_t gprsReconnectInterval = 60000; // 60 seconds
        // --- END OF ADDITION ---

        // GPRS disconnect tracking
        uint8_t gprsDisconnectCount = 0;
        uint64_t gprsDisconnectWindowStart = 0;
        const uint64_t gprsDisconnectWindow = 600000; // 10 minutes in milliseconds
        const uint8_t maxGprsDisconnects = 10;
        uint8_t recentSslFailureFlag = 0;

  private:
         
          // Generic Client pointer logic replaces native HTTPClient httpota;
          WiFiClientSecure wifiClient; // For WiFi
          
          static inline byte sIOConnectionStatus;
          
          String devsbotPassword= "";
          String devsbotSsid= "";

          String jwtToken="";
          
          const char* devsbotDefaultSsid= "Niraltek";
          const char* devsbotDefaultPassword= "Niraltek@SEM";

          String apSSID = "NTS_macid_";         
          const char* apPassword = "ntsiot@12345"; 

          String preSsid="";
          String prePassword="";

          String devsbotClusterID;
          String devsbotAuthToken;

          bool configArray[4]={0};
          
          int apiResponseCode;
          String apiResponse;
          String provisionData;
          String widgetData;

          int heartBeatInterval;
          bool aliveState=true;
          int devsbotheartBeatInterval;
          bool devsbotliveData;
          int devsbotDataInterval;
          bool connected =false;
          bool gotIp=false;
          IPAddress ip;
          IPAddress serverIP;
          int serverIpResult=0;
          bool dnstoip=0;
          bool devsbotauthenticationcheck;

          const int wifiWating=15000;
          uint8_t devsbotconnectivity=0;
          uint8_t deviceconnectivity=0;
          String connectivityType ="";

          unsigned long dbMessageTimestamp = 0;
          unsigned long devsbotStatus_Time = 0;

          String digitalInputPin;
          String digitalInputPullupPin;
          String analogInputPin;
           // Server Config
           const char* hostname = "sem-demo.devsbot.com";
           String server = "sem-demo.devsbot.com";
           const int port = 443;
           
           String AuthTokenApiURL= "https://sem-demo.devsbot.com/iotapi/device/first/provision";
           String deviceProvisionURL= "https://sem-demo.devsbot.com/iotapi/device/provision/data";
           String devsbotWidgetURL= "https://sem-demo.devsbot.com/iotapi/cluster/widget/pin";
           String devsbotOTAUpdateURL = "https://sem-demo.devsbot.com/iotapi/OTAfile/download";
           String firmwareVersionURL = "https://sem-demo.devsbot.com/iotapi/device/update/version";
           String devsbotDeviceStatusURL = "https://sem-demo.devsbot.com/iotapi/device/status"; 
           String devsbotDeviceLogURL = "https://sem-demo.devsbot.com/iotapi/iot/device/post";
           String energymeterJsonURL="https://sem-demo.devsbot.com/iotapi/meterjsonData";
           String ledStartStopApiURL="https://sem-demo.devsbot.com/iotapi/activity-trigger"; // specially for madhura steel*/
           String meterAddressURL="https://sem-demo.devsbot.com/iotapi/device/slaveid";
           String reverseURL="https://sem-demo.devsbot.com/iotapi/config/reset";

          void AuthToken(const char* authToken);
          bool AuthTokenAPI();
          bool deviceProvision();
          void deviceProvisionData();
          bool devicePreProvisionData();
          void firmwareUpdate();
          void widgetBegin();
          bool widgetAPI();
          void widgetPinInitialize();
          void firmwareVersionSend();
          void deviceFirmwareUpdate();
          void socketIOConnection();
          static void socketIOEvent(socketIOmessageType_t type, uint8_t * payload, size_t length);
          void devsbotAuthentication();
          void devsbotStatus();
          void widgetUpdate();
          void widgetVersionEdit();
          void sensorInput();
          void jsonInputSend(String dbInputMethod, String dbInputPin, String dbDeviceValue);
          void jsonInputSend(String MeterJsonData,String Energyjson);
          void deviceLogOTA(String dbDeviceLogOTAData);
};

extern Devsbot dBot;
#endif