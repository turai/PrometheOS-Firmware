#pragma once

#include "ListItems/listItem.h"
#include "ListItems/listItemBool.h"
#include "ListItems/listItemEnum.h"
#include "Scenes/scene.h"
#include "xppThread.h"

class wirelessAdapterSetupScene : public scene
{
  public:
    wirelessAdapterSetupScene();
    ~wirelessAdapterSetupScene();
    void update();
    void render();

  private:
    static void loadTextures();

    static void onFilePickerClosingCallback(sceneResult result, void *context, scene *scene);
    static void onSsidInputFieldClosingCallback(sceneResult result, void *context, scene *scene);
    static void onPasswordHexInputFieldClosingCallback(sceneResult result, void *context, scene *scene);
    static void onPasswordInputFieldClosingCallback(sceneResult result, void *context, scene *scene);

    static listItemEnum *createNetworkSecurityTypeEnum(wirelessAdapterSetupScene *ctx);
    static unsigned int onGetSecurityType(listItemEnum *sender, void *context);
    static void onSetSecurityType(listItemEnum *sender, void *context, unsigned int value);

    static listItemEnum *createModeEnum(wirelessAdapterSetupScene *ctx);
    static unsigned int onGetMode(listItemEnum *sender, void *context);
    static void onSetMode(listItemEnum *sender, void *context, unsigned int value);

    static listItemEnum *createChannelEnum(wirelessAdapterSetupScene *ctx);
    static unsigned int onGetChannel(listItemEnum *sender, void *context);
    static void onSetChannel(listItemEnum *sender, void *context, unsigned int value);

    static listItemBool *createXDKCompatibilityEnum(wirelessAdapterSetupScene *ctx);
    static unsigned char onGetXDKCompatibility(listItemBool *sender, void *context);
    static void onSetXDKCompatibility(listItemBool *sender, void *context, unsigned char value);

    static listItemEnum *createQosRateEnum(wirelessAdapterSetupScene *ctx);
    static unsigned int onGetQosRate(listItemEnum *sender, void *context);
    static void onSetQosRate(listItemEnum *sender, void *context, unsigned int value);

    void renderNetworkDisconnected();
    void renderHandshake();
    void renderMenu();
    void renderNetworkScanning();
    void renderNetworkList();
    void renderNetworkConnect();
    void renderConnecting();
    void renderConnectSucceeded();
    void renderConnectFailed();
    void renderDetailsLoading();
    void renderDetails();
    void renderFirmwareUpgrade();
    void renderFirmwareUpgradeFinished();
    void renderRebootConfirm();
    void renderFactoryResetConfirm();
    void renderDeviceRebooting();
    void renderSettings();

    enum signalQuality
    {
        sqBad,
        sqWeak,
        sqGood,
        sqExcellent,
    };
    void drawSignalIndicatorIcon(float x, float y, float w, float h, signalQuality quality);

    enum securityIndicator
    {
        siNone,
        siWPA,
        siWEP64,
        siWEP128,
    };
    void drawSecurityIndicatorIcon(float x, float y, float w, float h, securityIndicator indicator);

    networkAdapter::networkAdapterState adapterState;
    bool restartNetworkOnClose;

  public:
    struct foundNetwork
    {
        unsigned char bssid[6];
        unsigned char ssid[33];
        unsigned char signal;
        securityIndicator indicator;
        bool isInfrastructure;
        unsigned char channel;
    };

  private:
    union {
        struct
        {
        } cableUnplugged;
        struct
        {
        } handshaking;
        struct
        {
            networkAdapter::networkAdapterState menuOptions[8];
            unsigned char nMenuOptions;
            char selectedOption;
            AuthStatus authStatus;
            unsigned char ssid[33];
            char rssi;
        } adapterMenu;
        struct
        {
            unsigned char adapterName[33];
            unsigned char firmwareVersion[33];
            unsigned char radioChannel;
            unsigned char bssid[18];
            unsigned char ssid[33];
            AuthType authType;
            CipherCapability cipher;
            unsigned char currentChannel;
            RadioState radioState;
            unsigned char adapterMac[18];
            RegulatoryDomain regulatoryDomain;
            unsigned char channel;
            TxRateCode txRate;
        } details;
        struct
        {
            struct foundNetwork networks[16];
            unsigned char nFoundNetworks;
            char selectedNetwork;
        } networkList;
        struct
        {
            char fieldIndex;
            listItemEnum *modeList;
            listItemEnum *securityType;
            listItemEnum *channelList;
            unsigned char bssid[6];
            unsigned char ssid[33];
            unsigned char key[64];
            ConnectMode mode;
            char channel;
            AuthType authType;
            CipherCapability cipher;
        } networkConnect;
        struct
        {
            char fieldIndex;
            listItemBool *xdkCompatibility;
            listItemEnum *qosRate;
        } settings;
        struct
        {
            ConnectResponse response;
        } connecting;
        struct
        {
            xppFirmwareUpgradeResult result;
            unsigned long bytesSent;
            unsigned long bytesTotal;
        } firmwareUpdate;
    } uiState;
};