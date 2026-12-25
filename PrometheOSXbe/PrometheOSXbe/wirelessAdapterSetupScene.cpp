#include <algorithm>
#include <xtl.h>
#include <xgraphics.h>

#include "ListItems/listItem.h"
#include "ListItems/listItemBool.h"
#include "ListItems/listItemEnum.h"
#include "Scenes/filePickerScene.h"
#include "Scenes/hexpadScene.h"
#include "Scenes/keyboardScene.h"
#include "Scenes/sceneManager.h"
#include "component.h"
#include "context.h"
#include "drawing.h"
#include "meshUtility.h"
#include "network.h"
#include "stringUtility.h"
#include "theme.h"
#include "utils.h"
#include "vertexContainer.h"
#include "wirelessAdapterSetupScene.h"
#include "xppThread.h"

#include "WirelessAdapterIcons.h"

const int STATE_USER_INPUT_REQUIRED_FLAG = 1 << 31;

static LPDIRECT3DTEXTURE8 WirelessAdapterIcons = NULL;

// cant find if prom already has an xpr loader
void wirelessAdapterSetupScene::loadTextures()
{
    if (WirelessAdapterIcons != NULL)
    {
        return;
    }
    const unsigned char *section = (const unsigned char *)XLoadSection("WirelessAdapterIcons");
    const XPR_HEADER *xprHeader = (XPR_HEADER *)section;
    unsigned long videoMemSize = xprHeader->dwTotalSize - xprHeader->dwHeaderSize;
    unsigned char *videoMemory = (unsigned char *)D3D_AllocContiguousMemory(videoMemSize, D3DTEXTURE_ALIGNMENT);
    memcpy(videoMemory, section + xprHeader->dwHeaderSize, videoMemSize);

    LPDIRECT3DRESOURCE8 resourceDescriptor =
        (LPDIRECT3DRESOURCE8)(section + sizeof(XPR_HEADER) + WirelessAdapterIcons_SignalQuality_OFFSET);
    ASSERT(resourceDescriptor->Common & D3DCOMMON_TYPE_TEXTURE);
    resourceDescriptor->Register(videoMemory);
    WirelessAdapterIcons = (LPDIRECT3DTEXTURE8)resourceDescriptor;
}

enum NetworkSecurityType
{
    nstNone,
    nstWep64,
    nstWep128,
    nstWpaPsk
};

listItemEnum *wirelessAdapterSetupScene::createNetworkSecurityTypeEnum(wirelessAdapterSetupScene *ctx)
{
    listItemEnum *securityType = new listItemEnum(0, "Security:", ctx, &wirelessAdapterSetupScene::onGetSecurityType,
                                                  &wirelessAdapterSetupScene::onSetSecurityType);
    securityType->addOption("None");
    securityType->addOption("WEP-64");
    securityType->addOption("WEP-128");
    securityType->addOption("WPA-PSK");
    return securityType;
}

unsigned int wirelessAdapterSetupScene::onGetSecurityType(listItemEnum *sender, void *context)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    if (thiz->uiState.networkConnect.authType == atOpenNetwork && thiz->uiState.networkConnect.cipher == cNone)
    {
        return nstNone;
    }
    else if (thiz->uiState.networkConnect.authType == atWep && thiz->uiState.networkConnect.cipher == cWep64)
    {
        return nstWep64;
    }
    else if (thiz->uiState.networkConnect.authType == atWep && thiz->uiState.networkConnect.cipher == cWep128)
    {
        return nstWep128;
    }
    else if (thiz->uiState.networkConnect.authType == atWpaInfrastructure &&
             thiz->uiState.networkConnect.cipher == cWpaTkip)
    {
        return nstWpaPsk;
    }
    return nstNone;
}

void wirelessAdapterSetupScene::onSetSecurityType(listItemEnum *sender, void *context, unsigned int value)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    switch (value)
    {
    case nstNone:
        thiz->uiState.networkConnect.authType = atOpenNetwork;
        thiz->uiState.networkConnect.cipher = cNone;
        break;
    case nstWep64:
        thiz->uiState.networkConnect.authType = atWep;
        thiz->uiState.networkConnect.cipher = cWep64;
        break;
    case nstWep128:
        thiz->uiState.networkConnect.authType = atWep;
        thiz->uiState.networkConnect.cipher = cWep128;
        break;
    case nstWpaPsk:
        thiz->uiState.networkConnect.authType = atWpaInfrastructure;
        thiz->uiState.networkConnect.cipher = cWpaTkip;
        break;
    }
}

listItemEnum *wirelessAdapterSetupScene::createModeEnum(wirelessAdapterSetupScene *ctx)
{
    listItemEnum *modeType =
        new listItemEnum(0, "Mode:", ctx, &wirelessAdapterSetupScene::onGetMode, &wirelessAdapterSetupScene::onSetMode);
    modeType->addOption("Infrastructure");
    modeType->addOption("Ad-Hoc");
    return modeType;
}

unsigned int wirelessAdapterSetupScene::onGetMode(listItemEnum *sender, void *context)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    switch (thiz->uiState.networkConnect.mode)
    {
    case comAdHoc:
        return 1;
    default:
        return 0;
    }
}

void wirelessAdapterSetupScene::onSetMode(listItemEnum *sender, void *context, unsigned int value)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    switch (value)
    {
    case 1:
        thiz->uiState.networkConnect.mode = comAdHoc;
        break;
    case 0:
        thiz->uiState.networkConnect.mode = comInfrastructure;
        break;
    }
}

listItemEnum *wirelessAdapterSetupScene::createChannelEnum(wirelessAdapterSetupScene *ctx)
{
    listItemEnum *channelType = new listItemEnum(0, "Channel:", ctx, &wirelessAdapterSetupScene::onGetChannel,
                                                 &wirelessAdapterSetupScene::onSetChannel);
    for (char ch = 1; ch <= 14; ch++)
    {
        char label[8] = {0};
        sprintf(label, "%d", ch);
        channelType->addOption(label);
    }
    return channelType;
}

unsigned int wirelessAdapterSetupScene::onGetChannel(listItemEnum *sender, void *context)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    return thiz->uiState.networkConnect.channel - 1;
}

void wirelessAdapterSetupScene::onSetChannel(listItemEnum *sender, void *context, unsigned int value)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    thiz->uiState.networkConnect.channel = value + 1;
}

listItemBool *wirelessAdapterSetupScene::createXDKCompatibilityEnum(wirelessAdapterSetupScene *ctx)
{
    listItemBool *toggle =
        new listItemBool(0, "XDK Compatibility:", ctx, &wirelessAdapterSetupScene::onGetXDKCompatibility,
                         &wirelessAdapterSetupScene::onSetXDKCompatibility);
    return toggle;
}

unsigned char wirelessAdapterSetupScene::onGetXDKCompatibility(listItemBool *sender, void *context)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    const xppSettingsResponse *settings = networkAdapter::getSettings();
    if (settings == NULL)
    {
        return 0;
    }
    const xppSettingsTLVXDKCompatibility *xdkCompatibilityTlv =
        (xppSettingsTLVXDKCompatibility *)settings->getTLVByType(stXDKCompatibility);
    if (xdkCompatibilityTlv == NULL)
    {
        return 0;
    }
    return xdkCompatibilityTlv->isEnabled() ? 1 : 0;
}

#define QOS_RATE_STEP 5
#define QOS_RATE_MAX 100

listItemEnum *wirelessAdapterSetupScene::createQosRateEnum(wirelessAdapterSetupScene *ctx)
{
    listItemEnum *qosRate = new listItemEnum(0, "QoS Limit:", ctx, &wirelessAdapterSetupScene::onGetQosRate,
                                             &wirelessAdapterSetupScene::onSetQosRate);
    qosRate->addOption("Off");
    for (int rate = QOS_RATE_STEP; rate <= QOS_RATE_MAX; rate += QOS_RATE_STEP)
    {
        char label[16] = {0};
        sprintf(label, "%d Mbit/s", rate);
        qosRate->addOption(label);
    }
    return qosRate;
}

unsigned int wirelessAdapterSetupScene::onGetQosRate(listItemEnum *sender, void *context)
{
    const xppSettingsResponse *settings = networkAdapter::getSettings();
    if (settings == NULL)
    {
        return 0;
    }
    const xppSettingsTLVQosRate *qosRateTlv = (xppSettingsTLVQosRate *)settings->getTLVByType(stQosRate);
    if (qosRateTlv == NULL)
    {
        return 0;
    }
    // round to the nearest step, the adapter accepts any value 0..100
    unsigned int rate = min(QOS_RATE_MAX, qosRateTlv->getRate());
    return (rate + QOS_RATE_STEP / 2) / QOS_RATE_STEP;
}

void wirelessAdapterSetupScene::onSetQosRate(listItemEnum *sender, void *context, unsigned int value)
{
    XNADDR xna;
    XNetGetTitleXnAddr(&xna);
    networkAdapter::lockStateMachine();
    const unsigned char *dstMac = networkAdapter::getRouterMacAddr();
    xppSettingsTLVQosRate *qosRateTlv = new xppSettingsTLVQosRate();
    qosRateTlv->setRate((unsigned char)(value * QOS_RATE_STEP));
    xppSettingsUpdateRequest *settingsUpdateRequest = new xppSettingsUpdateRequest(&xna, dstMac, qosRateTlv, 1);
    networkAdapter::requestState(networkAdapter::naXSettingsUpdateRequest, settingsUpdateRequest);
    networkAdapter::unlockStateMachine();
}

void wirelessAdapterSetupScene::onSetXDKCompatibility(listItemBool *sender, void *context, unsigned char value)
{
    wirelessAdapterSetupScene *thiz = (wirelessAdapterSetupScene *)context;
    XNADDR xna;
    XNetGetTitleXnAddr(&xna);
    networkAdapter::lockStateMachine();
    const unsigned char *dstMac = networkAdapter::getRouterMacAddr();
    xppSettingsTLVXDKCompatibility *xdkCompatibilityTlv = new xppSettingsTLVXDKCompatibility();
    xdkCompatibilityTlv->setEnabled(value == 1 ? true : false);
    xppSettingsUpdateRequest *settingsUpdateRequest =
        new xppSettingsUpdateRequest(&xna, dstMac, xdkCompatibilityTlv, 1);
    networkAdapter::requestState(networkAdapter::naXSettingsUpdateRequest, settingsUpdateRequest);
    networkAdapter::unlockStateMachine();
}

void wirelessAdapterSetupScene::onFilePickerClosingCallback(sceneResult result, void *context, scene *scene)
{
    // wirelessAdapterSetupScene* self = (wirelessAdapterSetupScene*)context;
    if (result == sceneResultCancelled)
    {
        networkAdapter::lockStateMachine();
        networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
        networkAdapter::unlockStateMachine();
        return;
    }
    filePickerScene *closingScene = (filePickerScene *)scene;
    XNADDR xna;
    XNetGetTitleXnAddr(&xna);
    networkAdapter::lockStateMachine();
    const unsigned char *dstMac = networkAdapter::getRouterMacAddr();
    xppFirmwareUpgradeStartRequest *fwUpgradeStartRequest =
        new xppFirmwareUpgradeStartRequest(&xna, dstMac, (const char *)closingScene->getFilePath());
    networkAdapter::requestState(networkAdapter::naXFirmwareUpgradeStartRequest, fwUpgradeStartRequest);
    networkAdapter::unlockStateMachine();
}

void wirelessAdapterSetupScene::onSsidInputFieldClosingCallback(sceneResult result, void *context, scene *scene)
{
    wirelessAdapterSetupScene *self = (wirelessAdapterSetupScene *)context;
    if (result == sceneResultCancelled)
    {
        return;
    }
    keyboardScene *kbScene = (keyboardScene *)scene;
    char *value = kbScene->getText();
    unsigned long len = strnlen(value, 32);
    memcpy(self->uiState.networkConnect.ssid, value, len);
}

void wirelessAdapterSetupScene::onPasswordHexInputFieldClosingCallback(sceneResult result, void *context, scene *scene)
{
    wirelessAdapterSetupScene *self = (wirelessAdapterSetupScene *)context;
    if (result == sceneResultCancelled)
    {
        return;
    }
    hexpadScene *hpScene = (hexpadScene *)scene;
    char *value = hpScene->getText();
    unsigned long len = strnlen(value, 26);
    memcpy(self->uiState.networkConnect.key, value, len);
}

void wirelessAdapterSetupScene::onPasswordInputFieldClosingCallback(sceneResult result, void *context, scene *scene)
{
    wirelessAdapterSetupScene *self = (wirelessAdapterSetupScene *)context;
    if (result == sceneResultCancelled)
    {
        return;
    }
    keyboardScene *kbScene = (keyboardScene *)scene;
    char *value = kbScene->getText();
    unsigned long len = strnlen(value, 63);
    memcpy(self->uiState.networkConnect.key, value, len);
}

wirelessAdapterSetupScene::wirelessAdapterSetupScene()
{
    wirelessAdapterSetupScene::loadTextures();
    this->adapterState = networkAdapter::naNone;
    this->restartNetworkOnClose = false;

    if (context::getNetworkInitialized())
    {
        networkAdapter::startThread();
    }
}

wirelessAdapterSetupScene::~wirelessAdapterSetupScene()
{
    networkAdapter::closeThread();
    if (this->restartNetworkOnClose)
    {
        network::restart();
    }
}

static bool sortBySignalDesc(const struct wirelessAdapterSetupScene::foundNetwork &a,
                             const struct wirelessAdapterSetupScene::foundNetwork &b)
{
    return a.signal > b.signal;
}

void wirelessAdapterSetupScene::update()
{
    if (context::getNetworkInitialized())
    {
        if (!networkAdapter::isRunning())
        {
            networkAdapter::startThread();
        }
        if ((this->adapterState & STATE_USER_INPUT_REQUIRED_FLAG) == 0)
        {
            networkAdapter::networkAdapterState newState;
            networkAdapter::lockStateMachine();
            newState = networkAdapter::getAdapterState();
            if (this->adapterState != newState)
            {
                const networkAdapter::networkAdapterState oldState = this->adapterState;
                this->adapterState = newState;
                switch (newState)
                {
                case networkAdapter::naHandshakeCompleted: {
                    memset(&this->uiState.adapterMenu, 0x00, sizeof(this->uiState.adapterMenu));
                    const xppHandshakeResponse *handshakeResponse = networkAdapter::getHandshakeResponse();
                    if (handshakeResponse != NULL)
                    {
                        this->uiState.adapterMenu.nMenuOptions = 0;
                        this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.nMenuOptions++] =
                            networkAdapter::naNetworkListRequest;
                        this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.nMenuOptions++] =
                            networkAdapter::naDetailsRequest;
                        if (strncmp((const char *)handshakeResponse->getFirmwareVersion(), "xboxd", 5) == 0)
                        {
                            this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.nMenuOptions++] =
                                networkAdapter::naXSettingsRequest;
                            this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.nMenuOptions++] =
                                networkAdapter::naXFirmwareUpgradeStartRequest;
                            this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.nMenuOptions++] =
                                networkAdapter::naXFactoryResetRequest;
                            this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.nMenuOptions++] =
                                networkAdapter::naXRebootRequest;
                        }
                        this->uiState.adapterMenu.selectedOption = 0;
                    }
                    else
                    {
                        this->uiState.adapterMenu.nMenuOptions = 0;
                        this->uiState.adapterMenu.selectedOption = 0;
                    }
                    break;
                }
                case networkAdapter::naDetailsRequest:
                case networkAdapter::naDetailsRequested:
                case networkAdapter::naNetworkListRequest:
                case networkAdapter::naNetworkListRequested:
                    break;
                case networkAdapter::naDetails: {
                    memset(&this->uiState.details, 0x00, sizeof(this->uiState.details));
                    const xppHandshakeResponse *handshakeResponse = networkAdapter::getHandshakeResponse();
                    if (handshakeResponse != NULL)
                    {
                        memcpy(this->uiState.details.adapterName, handshakeResponse->getAdapterName(), 32);
                        memcpy(this->uiState.details.firmwareVersion, handshakeResponse->getFirmwareVersion(), 32);
                    }
                    const xppAdapterInfoResponse *adapterInfo = networkAdapter::getAdapterInfo();
                    if (adapterInfo != NULL)
                    {
                        const xppAdapterInfoTLVRadioChannel *radioChannelTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVRadioChannel>(tRadioChannel);
                        if (radioChannelTlv != NULL)
                        {
                            this->uiState.details.radioChannel = radioChannelTlv->getRadioChannel();
                        }
                        const xppAdapterInfoTLVBSSID *bssidTlv = adapterInfo->getTLV<xppAdapterInfoTLVBSSID>(tBssid);
                        if (bssidTlv != NULL)
                        {
                            const unsigned char *bssid = bssidTlv->getBSSID();
                            sprintf((char *)this->uiState.details.bssid, "%02X:%02X:%02X:%02X:%02X:%02X", bssid[0],
                                    bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
                        }
                        const xppAdapterInfoTLVSSID *ssidTlv = adapterInfo->getTLV<xppAdapterInfoTLVSSID>(tSsid);
                        if (ssidTlv != NULL)
                        {
                            memcpy(this->uiState.details.ssid, ssidTlv->getSSID(), 32);
                        }
                        const xppAdapterInfoTLVAuthType *authTypeTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVAuthType>(tAuthType);
                        if (authTypeTlv != NULL)
                        {
                            this->uiState.details.authType = authTypeTlv->getAuthType();
                        }
                        const xppAdapterInfoTLVEncTypeEcho *encTypeTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVEncTypeEcho>(tEncTypeEcho);
                        if (encTypeTlv != NULL)
                        {
                            this->uiState.details.cipher = encTypeTlv->getEncType();
                        }
                        const xppAdapterInfoTLVCurrentChannel *currentChannelTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVCurrentChannel>(tCurrentChannel);
                        if (currentChannelTlv != NULL)
                        {
                            this->uiState.details.currentChannel = currentChannelTlv->getCurrentChannel();
                        }
                        const xppAdapterInfoTLVRadioState *radioStateTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVRadioState>(tRadioState);
                        if (radioStateTlv != NULL)
                        {
                            this->uiState.details.radioState = radioStateTlv->getRadioState();
                        }
                        const xppAdapterInfoTLVAdapterMAC *adapterMacTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVAdapterMAC>(tAdapterMac);
                        if (adapterMacTlv != NULL)
                        {
                            const unsigned char *mac = adapterMacTlv->getAdapterMAC();
                            sprintf((char *)this->uiState.details.adapterMac, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0],
                                    mac[1], mac[2], mac[3], mac[4], mac[5]);
                        }
                        const xppAdapterInfoTLVRegulatoryDomain *regulatoryDomainTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVRegulatoryDomain>(tRegulatoryDomain);
                        if (regulatoryDomainTlv != NULL)
                        {
                            this->uiState.details.regulatoryDomain = regulatoryDomainTlv->getRegulatoryDomain();
                        }
                        const xppAdapterInfoTLVChannel *channelTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVChannel>(tChannel);
                        if (channelTlv != NULL)
                        {
                            this->uiState.details.channel = channelTlv->getChannel();
                        }
                        const xppAdapterInfoTLVTXRateCode *txRateTlv =
                            adapterInfo->getTLV<xppAdapterInfoTLVTXRateCode>(tTxRateCode);
                        if (txRateTlv != NULL)
                        {
                            this->uiState.details.txRate = txRateTlv->getTxRateCode();
                        }
                    }
                    break;
                }
                case networkAdapter::naNetworkList: {
                    this->uiState.networkList.nFoundNetworks = 0;
                    const xppNetworkListResponse *networkList = networkAdapter::getNetworkList();
                    if (networkList != NULL)
                    {
                        unsigned long len;
                        for (char i = 0; i < networkList->getNumNetworks(); i++)
                        {
                            const WirelessNetwork *xppNetwork = networkList->getNetwork(i);
                            struct foundNetwork *network =
                                &this->uiState.networkList.networks[this->uiState.networkList.nFoundNetworks++];
                            memset(network, 0x00, sizeof(struct foundNetwork));
                            memcpy(network->bssid, xppNetwork->bssid, 6);
                            len = strnlen((const char *)xppNetwork->ssid, 32);
                            memcpy(network->ssid, xppNetwork->ssid, len);
                            network->signal = xppNetwork->signal;
                            network->isInfrastructure = xppNetwork->isInfrastructure;
                            network->channel = min(max(xppNetwork->channel, 1), 14);
                            if (xppNetwork->securityStatus & (ssWpa | ssWpa2))
                            {
                                if (xppNetwork->cipherCapabilities & (cWpaCcmpAes | cWpaTkip | cWpa2CcmpAes))
                                {
                                    network->indicator = siWPA;
                                    continue;
                                }
                            }
                            if (xppNetwork->securityStatus & ssPrivacy)
                            {
                                if (xppNetwork->cipherCapabilities & cWep128)
                                {
                                    network->indicator = siWEP128;
                                    continue;
                                }
                                if (xppNetwork->cipherCapabilities & cWep64)
                                {
                                    network->indicator = siWEP64;
                                    continue;
                                }
                            }
                        }
                        std::sort(this->uiState.networkList.networks,
                                  this->uiState.networkList.networks + this->uiState.networkList.nFoundNetworks,
                                  sortBySignalDesc);
                        this->uiState.networkList.selectedNetwork = 0;
                    }
                    break;
                }
                case networkAdapter::naConnectRequest:
                case networkAdapter::naConnectRequested:
                    break;
                case networkAdapter::naConnected:
                    this->restartNetworkOnClose = true;
                    this->uiState.connecting.response = networkAdapter::getConnectionResult();
                    break;
                case networkAdapter::naConnectionError:
                    this->uiState.connecting.response = networkAdapter::getConnectionResult();
                    break;
                case networkAdapter::naXFirmwareUpgradeStartRequest:
                case networkAdapter::naXFirmwareUpgradeStartRequested:
                case networkAdapter::naXFirmwareUpgradeChunkRequest:
                case networkAdapter::naXFirmwareUpgradeChunkRequested:
                case networkAdapter::naXFirmwareUpgradeFinishRequest:
                case networkAdapter::naXFirmwareUpgradeFinishRequested: {
                    this->uiState.firmwareUpdate.result = networkAdapter::getFirmwareUpgradeResult();
                    this->uiState.firmwareUpdate.bytesTotal = networkAdapter::getFirmwareUpgradeTotalBytes();
                    this->uiState.firmwareUpdate.bytesSent = networkAdapter::getFirmwareUpgradeTotalSentBytes();
                    break;
                }
                case networkAdapter::naXFirmwareUpgradeFinished:
                    this->uiState.firmwareUpdate.result = networkAdapter::getFirmwareUpgradeResult();
                    break;
                case networkAdapter::naXSettingsRequest:
                case networkAdapter::naXSettingsRequested:
                case networkAdapter::naXSettings:
                case networkAdapter::naXSettingsUpdateRequest:
                case networkAdapter::naXSettingsUpdateRequested: {
                    // only set up when entering the settings page; moving between the settings
                    // states (update sent, reply received) keeps the rows and the focus
                    switch (oldState)
                    {
                    case networkAdapter::naXSettingsRequest:
                    case networkAdapter::naXSettingsRequested:
                    case networkAdapter::naXSettings:
                    case networkAdapter::naXSettingsUpdateRequest:
                    case networkAdapter::naXSettingsUpdateRequested:
                        break;
                    default:
                        this->uiState.settings.fieldIndex = 0;
                        this->uiState.settings.xdkCompatibility =
                            wirelessAdapterSetupScene::createXDKCompatibilityEnum(this);
                        this->uiState.settings.qosRate = wirelessAdapterSetupScene::createQosRateEnum(this);
                        break;
                    }
                    break;
                }
                }
            }
            switch (newState)
            {
            case networkAdapter::naHandshakeCompleted: {
                const xppHandshakeResponse *handshakeResponse = networkAdapter::getHandshakeResponse();
                if (handshakeResponse != NULL)
                {
                    memcpy(this->uiState.adapterMenu.ssid, handshakeResponse->getSsid(), 32);
                    this->uiState.adapterMenu.authStatus = handshakeResponse->getAuthStatus();
                }
                const xppBeaconResponse *beaconResponse = networkAdapter::getBeaconResponse();
                if (beaconResponse != NULL)
                {
                    this->uiState.adapterMenu.authStatus = beaconResponse->getAuthStatus();
                    this->uiState.adapterMenu.rssi = beaconResponse->getSmoothedRssi();
                }
                break;
            }
            }
            networkAdapter::unlockStateMachine();
        }
    }
    else
    {
        this->adapterState = networkAdapter::naNone;
        network::init();
    }

    switch (this->adapterState)
    {
    case networkAdapter::naNone:
    case networkAdapter::naHandshake:
    case networkAdapter::naHandshaking:
        if (inputManager::buttonPressed(JoystickButtonB))
        {

            sceneManager::popScene();
            return;
        }
        break;
    case networkAdapter::naDetailsRequested:
    case networkAdapter::naNetworkListRequested:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
            networkAdapter::unlockStateMachine();
        }
        break;
    case networkAdapter::naHandshakeCompleted:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            sceneManager::popScene();
            return;
        }
        if (inputManager::buttonPressed(JoystickButtonDpadDown))
        {
            this->uiState.adapterMenu.selectedOption =
                min(this->uiState.adapterMenu.selectedOption + 1, this->uiState.adapterMenu.nMenuOptions - 1);
        }
        if (inputManager::buttonPressed(JoystickButtonDpadUp))
        {
            this->uiState.adapterMenu.selectedOption = max(this->uiState.adapterMenu.selectedOption - 1, 0);
        }
        if (inputManager::buttonPressed(JoystickButtonA))
        {
            switch (this->uiState.adapterMenu.menuOptions[this->uiState.adapterMenu.selectedOption])
            {
            case networkAdapter::naNetworkListRequest:
                networkAdapter::lockStateMachine();
                networkAdapter::requestState(networkAdapter::naNetworkListRequest, NULL);
                networkAdapter::unlockStateMachine();
                break;
            case networkAdapter::naDetailsRequest:
                networkAdapter::lockStateMachine();
                networkAdapter::requestState(networkAdapter::naDetailsRequest, NULL);
                networkAdapter::unlockStateMachine();
                break;
            case networkAdapter::naXFirmwareUpgradeStartRequest: {
                sceneContainer *container =
                    new sceneContainer(sceneItemGenericScene, new filePickerScene(filePickerTypeRouter), "", this,
                                       onFilePickerClosingCallback);
                sceneManager::pushScene(container);
                return;
            }
            case networkAdapter::naXFactoryResetRequest:
                this->adapterState = (networkAdapter::networkAdapterState)(networkAdapter::naXFactoryResetRequest |
                                                                           STATE_USER_INPUT_REQUIRED_FLAG);
                break;
            case networkAdapter::naXRebootRequest:
                this->adapterState = (networkAdapter::networkAdapterState)(networkAdapter::naXRebootRequest |
                                                                           STATE_USER_INPUT_REQUIRED_FLAG);
                break;
            case networkAdapter::naXSettingsRequest:
                networkAdapter::lockStateMachine();
                networkAdapter::requestState(networkAdapter::naXSettingsRequest, NULL);
                networkAdapter::unlockStateMachine();
                break;
            }
        }
        break;
    case networkAdapter::naDetails:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
            networkAdapter::unlockStateMachine();
        }
        break;
    case networkAdapter::naNetworkList:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
            networkAdapter::unlockStateMachine();
        }
        if (inputManager::buttonPressed(JoystickButtonDpadDown))
        {
            if (this->uiState.networkList.nFoundNetworks > 0)
            {
                this->uiState.networkList.selectedNetwork =
                    min(this->uiState.networkList.selectedNetwork + 1, this->uiState.networkList.nFoundNetworks - 1);
            }
        }
        if (inputManager::buttonPressed(JoystickButtonDpadUp))
        {
            this->uiState.networkList.selectedNetwork = max(this->uiState.networkList.selectedNetwork - 1, 0);
        }
        if (inputManager::buttonPressed(JoystickButtonY))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naNetworkListRequest, NULL);
            networkAdapter::unlockStateMachine();
        }
        else if (inputManager::buttonPressed(JoystickButtonX))
        {
            this->adapterState =
                (networkAdapter::networkAdapterState)(this->adapterState | STATE_USER_INPUT_REQUIRED_FLAG);
            memset(&this->uiState.networkConnect, 0x00, sizeof(this->uiState.networkConnect));
            this->uiState.networkConnect.authType = atOpenNetwork;
            this->uiState.networkConnect.cipher = cNone;
            this->uiState.networkConnect.mode = comInfrastructure;
            this->uiState.networkConnect.channel = 1;
            this->uiState.networkConnect.modeList = wirelessAdapterSetupScene::createModeEnum(this);
            this->uiState.networkConnect.securityType = wirelessAdapterSetupScene::createNetworkSecurityTypeEnum(this);
            this->uiState.networkConnect.channelList = wirelessAdapterSetupScene::createChannelEnum(this);
        }
        else if (inputManager::buttonPressed(JoystickButtonA))
        {
            this->adapterState =
                (networkAdapter::networkAdapterState)(this->adapterState | STATE_USER_INPUT_REQUIRED_FLAG);
            struct foundNetwork selectedNetwork =
                this->uiState.networkList.networks[this->uiState.networkList.selectedNetwork];
            memset(&this->uiState.networkConnect, 0x00, sizeof(this->uiState.networkConnect));
            memcpy(this->uiState.networkConnect.bssid, selectedNetwork.bssid, 6);
            unsigned long len = strnlen((const char *)selectedNetwork.ssid, 33);
            memcpy(this->uiState.networkConnect.ssid, selectedNetwork.ssid, len);
            switch (selectedNetwork.indicator)
            {
            case siWPA:
                this->uiState.networkConnect.authType = atWpaInfrastructure;
                this->uiState.networkConnect.cipher = cWpaTkip;
                break;
            case siWEP64:
                this->uiState.networkConnect.authType = atWep;
                this->uiState.networkConnect.cipher = cWep64;
                break;
            case siWEP128:
                this->uiState.networkConnect.authType = atWep;
                this->uiState.networkConnect.cipher = cWep128;
                break;
            default:
                this->uiState.networkConnect.authType = atOpenNetwork;
                this->uiState.networkConnect.cipher = cNone;
                break;
            }
            this->uiState.networkConnect.mode = selectedNetwork.isInfrastructure ? comInfrastructure : comAdHoc;
            this->uiState.networkConnect.channel = selectedNetwork.channel;
            this->uiState.networkConnect.modeList = wirelessAdapterSetupScene::createModeEnum(this);
            this->uiState.networkConnect.securityType = wirelessAdapterSetupScene::createNetworkSecurityTypeEnum(this);
            this->uiState.networkConnect.channelList = wirelessAdapterSetupScene::createChannelEnum(this);
        }
        break;
    case networkAdapter::naNetworkList | STATE_USER_INPUT_REQUIRED_FLAG: {
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            delete this->uiState.networkConnect.modeList;
            delete this->uiState.networkConnect.securityType;
            delete this->uiState.networkConnect.channelList;
            this->uiState.networkConnect.modeList = NULL;
            this->uiState.networkConnect.securityType = NULL;
            this->uiState.networkConnect.channelList = NULL;
            this->adapterState = networkAdapter::naNetworkListRequested;
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naNetworkListRequest, NULL);
            networkAdapter::unlockStateMachine();
            return;
        }
        unsigned char currentFieldIndex = 0;
        // edit ssid
        if (this->uiState.networkConnect.fieldIndex == currentFieldIndex++ &&
            inputManager::buttonPressed(JoystickButtonA))
        {
            sceneContainer *container = new sceneContainer(
                sceneItemGenericScene,
                new keyboardScene(32, "Edit SSID", "", (const char *)this->uiState.networkConnect.ssid), "", this,
                onSsidInputFieldClosingCallback);
            sceneManager::pushScene(container);
            return;
        }
        // adhoc/infra
        if (this->uiState.networkConnect.fieldIndex == currentFieldIndex++)
        {
            listItemEnum *networkModeEnum = this->uiState.networkConnect.modeList;
            unsigned int current = networkModeEnum->getValue(), max = networkModeEnum->getCount();
            if (inputManager::buttonPressed(JoystickButtonLeftTrigger))
            {
                networkModeEnum->setValue(current == 0 ? max - 1 : current - 1);
            }
            else if (inputManager::buttonPressed(JoystickButtonRightTrigger))
            {
                networkModeEnum->setValue((current + 1) % max);
            }
        }
        if (this->uiState.networkConnect.mode == comAdHoc &&
            this->uiState.networkConnect.fieldIndex == currentFieldIndex++)
        {
            listItemEnum *channelEnum = this->uiState.networkConnect.channelList;
            unsigned int current = channelEnum->getValue(), max = channelEnum->getCount();
            if (inputManager::buttonPressed(JoystickButtonLeftTrigger))
            {
                channelEnum->setValue(current == 0 ? max - 1 : current - 1);
            }
            else if (inputManager::buttonPressed(JoystickButtonRightTrigger))
            {
                channelEnum->setValue((current + 1) % max);
            }
        }
        listItemEnum *securityTypeEnum = this->uiState.networkConnect.securityType;
        // security
        if (this->uiState.networkConnect.fieldIndex == currentFieldIndex++)
        {
            unsigned int current = securityTypeEnum->getValue(), max = securityTypeEnum->getCount();
            if (inputManager::buttonPressed(JoystickButtonLeftTrigger))
            {
                securityTypeEnum->setValue(current == 0 ? max - 1 : current - 1);
            }
            else if (inputManager::buttonPressed(JoystickButtonRightTrigger))
            {
                securityTypeEnum->setValue((current + 1) % max);
            }
        }
        switch (securityTypeEnum->getValue())
        {
        case nstNone:
            break;
        case nstWep64:
            if (this->uiState.networkConnect.fieldIndex == currentFieldIndex++ &&
                inputManager::buttonPressed(JoystickButtonA))
            {
                sceneContainer *container =
                    new sceneContainer(sceneItemGenericScene,
                                       new hexpadScene(hexpadTypeWep64Key, "Enter WEP64 key", "",
                                                       (const char *)this->uiState.networkConnect.key),
                                       "", this, onPasswordHexInputFieldClosingCallback);
                sceneManager::pushScene(container);
                return;
            }
            break;
        case nstWep128:
            if (this->uiState.networkConnect.fieldIndex == currentFieldIndex++ &&
                inputManager::buttonPressed(JoystickButtonA))
            {
                sceneContainer *container =
                    new sceneContainer(sceneItemGenericScene,
                                       new hexpadScene(hexpadTypeWep128Key, "Enter WEP128 key", "",
                                                       (const char *)this->uiState.networkConnect.key),
                                       "", this, onPasswordHexInputFieldClosingCallback);
                sceneManager::pushScene(container);
                return;
            }
            break;
        case nstWpaPsk:
            if (this->uiState.networkConnect.fieldIndex == currentFieldIndex++ &&
                inputManager::buttonPressed(JoystickButtonA))
            {
                sceneContainer *container = new sceneContainer(
                    sceneItemGenericScene,
                    new keyboardScene(63, "Enter network password", "", (const char *)this->uiState.networkConnect.key),
                    "", this, onPasswordInputFieldClosingCallback);
                sceneManager::pushScene(container);
                return;
            }
            break;
        }
        if (inputManager::buttonPressed(JoystickButtonDpadDown))
        {
            this->uiState.networkConnect.fieldIndex =
                min(currentFieldIndex - 1, this->uiState.networkConnect.fieldIndex + 1);
        }
        if (inputManager::buttonPressed(JoystickButtonDpadUp))
        {
            this->uiState.networkConnect.fieldIndex = max(0, this->uiState.networkConnect.fieldIndex - 1);
        }
        if (inputManager::buttonPressed(JoystickButtonY))
        {
            XNADDR xna;
            XNetGetTitleXnAddr(&xna);
            networkAdapter::lockStateMachine();
            const unsigned char *dstMac = networkAdapter::getRouterMacAddr();
            xppConnectRequest *connectRequest = new xppConnectRequest(&xna, dstMac);
            if (memcmp(this->uiState.networkConnect.bssid, "\x00\x00\x00\x00\x00\x00", 6) != 0)
            {
                xppConnectTLVBssid *bssidTlv = new xppConnectTLVBssid();
                bssidTlv->setBSSID(this->uiState.networkConnect.bssid);
                connectRequest->addTLV((xppConnectTLV *)bssidTlv);
            }
            xppConnectTLVSsid *ssidTlv = new xppConnectTLVSsid();
            ssidTlv->setSSID(this->uiState.networkConnect.ssid);
            connectRequest->addTLV((xppConnectTLV *)ssidTlv);
            xppConnectTLVOperatingMode *operatingModeTlv = new xppConnectTLVOperatingMode();
            operatingModeTlv->setOperatingMode(this->uiState.networkConnect.mode);
            connectRequest->addTLV((xppConnectTLV *)operatingModeTlv);
            if (this->uiState.networkConnect.mode == comAdHoc)
            {
                xppConnectTLVChannel *channelTlv = new xppConnectTLVChannel();
                channelTlv->setChannel(this->uiState.networkConnect.channel);
                connectRequest->addTLV((xppConnectTLV *)channelTlv);
            }
            xppConnectTLVWpaAuthenc *wpaAuthEncTlv = new xppConnectTLVWpaAuthenc();
            xppConnectTLVInitialEncType *encTypeTlv = new xppConnectTLVInitialEncType();
            if (this->uiState.networkConnect.authType == atOpenNetwork && this->uiState.networkConnect.cipher == cNone)
            {
                wpaAuthEncTlv->setWpaAuthEncoding(waeOpen);
                encTypeTlv->setInitialEncodingType(ietOpen);
            }
            else if (this->uiState.networkConnect.authType == atWep && this->uiState.networkConnect.cipher == cWep64)
            {
                wpaAuthEncTlv->setWpaAuthEncoding(waeOpen);
                encTypeTlv->setInitialEncodingType(ietWep64);
                unsigned char key[5];
                stringUtility::hexCharsToBytes((const char *)this->uiState.networkConnect.key, 10, key, 5);
                xppConnectTLVWepKeySlot0 *wepKeyTlv = new xppConnectTLVWepKeySlot0();
                wepKeyTlv->setKey((unsigned char *)key);
                connectRequest->addTLV((xppConnectTLV *)wepKeyTlv);
            }
            else if (this->uiState.networkConnect.authType == atWep && this->uiState.networkConnect.cipher == cWep128)
            {
                wpaAuthEncTlv->setWpaAuthEncoding(waeOpen);
                encTypeTlv->setInitialEncodingType(ietWep128);
                unsigned char key[13];
                stringUtility::hexCharsToBytes((const char *)this->uiState.networkConnect.key, 26, key, 13);
                xppConnectTLVWep128Key *wepKeyTlv = new xppConnectTLVWep128Key();
                wepKeyTlv->setKey((unsigned char *)key);
                connectRequest->addTLV((xppConnectTLV *)wepKeyTlv);
            }
            else if (this->uiState.networkConnect.authType == atWpaInfrastructure &&
                     this->uiState.networkConnect.cipher == cWpaTkip)
            {
                encTypeTlv->setInitialEncodingType(ietUnspecified);
                wpaAuthEncTlv->setWpaAuthEncoding(waeWpaInfra);
                xppConnectTLVWpaKey *wpaKeyTlv = new xppConnectTLVWpaKey();
                wpaKeyTlv->setKey((unsigned char *)this->uiState.networkConnect.key);
                connectRequest->addTLV((xppConnectTLV *)wpaKeyTlv);
            }
            connectRequest->addTLV((xppConnectTLV *)wpaAuthEncTlv);
            connectRequest->addTLV((xppConnectTLV *)encTypeTlv);
            networkAdapter::requestState(networkAdapter::naConnectRequest, (xppCommand *)connectRequest);
            networkAdapter::unlockStateMachine();
            delete this->uiState.networkConnect.modeList;
            delete this->uiState.networkConnect.securityType;
            delete this->uiState.networkConnect.channelList;
            this->uiState.networkConnect.modeList = NULL;
            this->uiState.networkConnect.securityType = NULL;
            this->uiState.networkConnect.channelList = NULL;
            this->adapterState = networkAdapter::naConnectRequested;
            return;
        }
        break;
    }
    case networkAdapter::naConnected:
    case networkAdapter::naConnectionError:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
            networkAdapter::unlockStateMachine();
        }
        break;
    case networkAdapter::naXFirmwareUpgradeStartRequest:
    case networkAdapter::naXFirmwareUpgradeStartRequested:
    case networkAdapter::naXFirmwareUpgradeChunkRequest:
    case networkAdapter::naXFirmwareUpgradeChunkRequested:
    case networkAdapter::naXFirmwareUpgradeFinishRequest:
    case networkAdapter::naXFirmwareUpgradeFinishRequested:
    case networkAdapter::naXFirmwareUpgradeFinished:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
            networkAdapter::unlockStateMachine();
        }
        break;
    case networkAdapter::naXFactoryResetRequest | STATE_USER_INPUT_REQUIRED_FLAG:
        if (inputManager::buttonPressed(JoystickButtonA))
        {
            this->adapterState =
                (networkAdapter::networkAdapterState)(this->adapterState & ~STATE_USER_INPUT_REQUIRED_FLAG);
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naXFactoryResetRequest, NULL);
            networkAdapter::unlockStateMachine();
            return;
        }
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            this->adapterState = networkAdapter::naHandshakeCompleted;
            return;
        }
        break;
    case networkAdapter::naXRebootRequest | STATE_USER_INPUT_REQUIRED_FLAG:
        if (inputManager::buttonPressed(JoystickButtonA))
        {
            this->adapterState =
                (networkAdapter::networkAdapterState)(this->adapterState & ~STATE_USER_INPUT_REQUIRED_FLAG);
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naXRebootRequest, NULL);
            networkAdapter::unlockStateMachine();
            return;
        }
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            this->adapterState = networkAdapter::naHandshakeCompleted;
            return;
        }
        break;
    case networkAdapter::naXSettings:
        if (inputManager::buttonPressed(JoystickButtonB))
        {
            networkAdapter::lockStateMachine();
            networkAdapter::requestState(networkAdapter::naHandshakeCompleted, NULL);
            networkAdapter::unlockStateMachine();
            delete this->uiState.settings.xdkCompatibility;
            this->uiState.settings.xdkCompatibility = NULL;
            delete this->uiState.settings.qosRate;
            this->uiState.settings.qosRate = NULL;
            // otherwise uistate.settings will be read and crash
            // not in the mood to fix this elegantly rn
            this->adapterState = networkAdapter::naHandshaking;
            break; // the rows are gone, don't handle the rest of the input
        }
        if (inputManager::buttonPressed(JoystickButtonDpadDown))
        {
            this->uiState.settings.fieldIndex =
                min(1, this->uiState.settings.fieldIndex + 1);
        }
        if (inputManager::buttonPressed(JoystickButtonDpadUp))
        {
            this->uiState.settings.fieldIndex = max(0, this->uiState.settings.fieldIndex - 1);
        }
        if (this->uiState.settings.fieldIndex == 0) // xdk
        {
            if (inputManager::buttonPressed(JoystickButtonLeftTrigger) ||
                inputManager::buttonPressed(JoystickButtonRightTrigger))
            {
                listItemBool *xdkCompatibility = this->uiState.settings.xdkCompatibility;
                xdkCompatibility->toggleValue();
            }
        }
        else if (this->uiState.settings.fieldIndex == 1) // qos
        {
            listItemEnum *qosRate = this->uiState.settings.qosRate;
            unsigned int current = qosRate->getValue();
            unsigned int max = qosRate->getCount();
            if (inputManager::buttonPressed(JoystickButtonLeftTrigger))
            {
                qosRate->setValue(current == 0 ? max - 1 : current - 1);
            }
            else if (inputManager::buttonPressed(JoystickButtonRightTrigger))
            {
                qosRate->setValue((current + 1) % max);
            }
        }
        break;
    }
}

void wirelessAdapterSetupScene::render()
{
    component::panel(theme::getPanelFillColor(), theme::getPanelStrokeColor(), 16, 16, 688, 488);
    drawing::drawBitmapStringAligned(context::getBitmapFontMedium(), "Wireless Adapter Setup",
                                     theme::getHeaderTextColor(), theme::getHeaderAlign(), 40, theme::getHeaderY(),
                                     640);
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "\xC2\xA2 Back", theme::getFooterTextColor(),
                                     horizAlignmentRight, 40, theme::getFooterY(), 640);
    switch (this->adapterState)
    {
    case networkAdapter::naNone:
        this->renderNetworkDisconnected();
        break;
    case networkAdapter::naHandshake:
    case networkAdapter::naHandshaking:
        this->renderHandshake();
        break;
    case networkAdapter::naHandshakeCompleted:
        this->renderMenu();
        break;
    case networkAdapter::naNetworkListRequest:
    case networkAdapter::naNetworkListRequested:
        this->renderNetworkScanning();
        break;
    case networkAdapter::naNetworkList | STATE_USER_INPUT_REQUIRED_FLAG:
        this->renderNetworkConnect();
        break;
    case networkAdapter::naNetworkList:
        this->renderNetworkList();
        break;
    case networkAdapter::naConnectRequest:
    case networkAdapter::naConnectRequested:
        this->renderConnecting();
        break;
    case networkAdapter::naConnected:
        this->renderConnectSucceeded();
        break;
    case networkAdapter::naConnectionError:
        this->renderConnectFailed();
        break;
    case networkAdapter::naDetailsRequest:
    case networkAdapter::naDetailsRequested:
        this->renderDetailsLoading();
        break;
    case networkAdapter::naDetails:
        this->renderDetails();
        break;
    case networkAdapter::naXFirmwareUpgradeStartRequest:
    case networkAdapter::naXFirmwareUpgradeStartRequested:
    case networkAdapter::naXFirmwareUpgradeChunkRequest:
    case networkAdapter::naXFirmwareUpgradeChunkRequested:
    case networkAdapter::naXFirmwareUpgradeFinishRequest:
    case networkAdapter::naXFirmwareUpgradeFinishRequested:
        this->renderFirmwareUpgrade();
        break;
    case networkAdapter::naXFirmwareUpgradeFinished:
        this->renderFirmwareUpgradeFinished();
        break;
    case networkAdapter::naXRebootRequest | STATE_USER_INPUT_REQUIRED_FLAG:
        this->renderRebootConfirm();
        break;
    case networkAdapter::naXFactoryResetRequest | STATE_USER_INPUT_REQUIRED_FLAG:
        this->renderFactoryResetConfirm();
        break;
    case networkAdapter::naXRebootRequest:
    case networkAdapter::naXRebootRequested:
    case networkAdapter::naXFactoryResetRequest:
    case networkAdapter::naXFactoryResetRequested:
        this->renderDeviceRebooting();
        break;
    case networkAdapter::naXSettingsRequest:
    case networkAdapter::naXSettingsRequested:
    case networkAdapter::naXSettings:
    case networkAdapter::naXSettingsUpdateRequest:
    case networkAdapter::naXSettingsUpdateRequested:
        this->renderSettings();
        break;
    }
}

void wirelessAdapterSetupScene::renderNetworkDisconnected()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    const char *disconnectedText = "Network cable disconnected";
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), disconnectedText, theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderHandshake()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    const char *connectingText = "Connecting to wireless adapter";
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), connectingText, theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::drawSignalIndicatorIcon(float x, float y, float w, float h, signalQuality quality)
{
    LPDIRECT3DDEVICE8 d3dDevice = context::getD3dDevice();
    d3dDevice->SetTexture(0, WirelessAdapterIcons);
    math::sizeF iconSize(w, h);
    const float iconWidth = 32.0f / 256.0f;
    math::rectF iconUv(0.0f, 0.0f, iconWidth, 1.0f);
    switch (quality)
    {
    case sqBad:
        iconUv.x = 0.0f;
        break;
    case sqWeak:
        iconUv.x = iconWidth;
        break;
    case sqGood:
        iconUv.x = 2.0f * iconWidth;
        break;
    case sqExcellent:
        iconUv.x = 3.0f * iconWidth;
        break;
    }
    vertexContainer *vertices = new vertexContainer();
    meshUtility::appendQuadXY(
        vertices, math::vec3F(x - 0.5f, (float)context::getBufferHeight() - (y + iconSize.height) - 0.5f, 0), iconSize,
        iconUv, 0xFFFFFFFF);
    d3dDevice->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (vertices->size() / sizeof(vertex)) / 3, vertices->get(),
                               sizeof(vertex));
    delete vertices;
}

void wirelessAdapterSetupScene::drawSecurityIndicatorIcon(float x, float y, float w, float h,
                                                          securityIndicator indicator)
{
    LPDIRECT3DDEVICE8 d3dDevice = context::getD3dDevice();
    d3dDevice->SetTexture(0, WirelessAdapterIcons);
    math::sizeF iconSize(w, h);
    const float iconWidth = 32.0f / 256.0f;
    math::rectF iconUv(0.0f, 0.0f, iconWidth, 1.0f);
    switch (indicator)
    {
    case siWPA:
        iconUv.x = iconWidth * 4.0f;
        break;
    case siWEP64:
    case siWEP128:
        iconUv.x = iconWidth * 5.0f;
        break;
    }
    vertexContainer *vertices = new vertexContainer();
    meshUtility::appendQuadXY(
        vertices, math::vec3F(x - 0.5f, (float)context::getBufferHeight() - (y + iconSize.height) - 0.5f, 0), iconSize,
        iconUv, 0xFFFFFFFF);
    d3dDevice->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (vertices->size() / sizeof(vertex)) / 3, vertices->get(),
                               sizeof(vertex));
    delete vertices;
}

void wirelessAdapterSetupScene::renderMenu()
{
    switch (this->uiState.adapterMenu.authStatus)
    {
    case asOpenOrIdle:
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Adapter not associated",
                                         theme::getHeaderTextColor(), horizAlignmentCenter, 193, 88, 322);
        break;
    case asAssociating:
    case asWepAssocInProgress:
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Connecting", theme::getHeaderTextColor(),
                                         horizAlignmentCenter, 193, 88, 322);
        break;
    case asAuthenticated: {
        char ssidText[64] = {0};
        sprintf(ssidText, "Connected to: %s", this->uiState.adapterMenu.ssid);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), ssidText, theme::getHeaderTextColor(),
                                         horizAlignmentLeft, 193, 75, 290);
        char rssiText[32] = {0};
        sprintf(rssiText, "Signal strength: %ddBm", this->uiState.adapterMenu.rssi);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), rssiText, theme::getHeaderTextColor(),
                                         horizAlignmentLeft, 193, 100, 322);
        signalQuality quality = sqExcellent;
        if (this->uiState.adapterMenu.rssi < -80)
        {
            quality = sqBad;
        }
        else if (this->uiState.adapterMenu.rssi < -70)
        {
            quality = sqWeak;
        }
        else if (this->uiState.adapterMenu.rssi < -60)
        {
            quality = sqGood;
        }
        this->drawSignalIndicatorIcon(483.0f, 87.5f, 32.0f, 32.0f, quality);
        break;
    }
    }
    int yPos =
        (context::getBufferHeight() / 2) + theme::getCenterOffset() - this->uiState.adapterMenu.nMenuOptions * 40 + 100;
    for (char i = 0; i < this->uiState.adapterMenu.nMenuOptions; i++)
    {
        char *buttonLabel;
        switch (this->uiState.adapterMenu.menuOptions[i])
        {
        case networkAdapter::naDetailsRequest:
            buttonLabel = "Properties";
            break;
        case networkAdapter::naNetworkListRequest:
            buttonLabel = "Scan networks";
            break;
        case networkAdapter::naXFirmwareUpgradeStartRequest:
            buttonLabel = "Firmware update";
            break;
        case networkAdapter::naXRebootRequest:
            buttonLabel = "Reboot device";
            break;
        case networkAdapter::naXFactoryResetRequest:
            buttonLabel = "Factory reset";
            break;
        case networkAdapter::naXSettingsRequest:
            buttonLabel = "Settings";
            break;
        default:
            buttonLabel = "UNKNOWN";
        }
        component::button(this->uiState.adapterMenu.selectedOption == i, false, buttonLabel, 193, yPos += 40, 322, 30);
    }
    drawing::drawBitmapString(context::getBitmapFontSmall(), "\xC2\xA1 Select", theme::getFooterTextColor(), 40,
                              theme::getFooterY());
}

void wirelessAdapterSetupScene::renderNetworkScanning()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    const char *scanningText = "Scanning for networks";
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), scanningText, theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderNetworkList()
{
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Networks in range", theme::getHeaderTextColor(),
                                     horizAlignmentCenter, 193, 88, 322);
    drawing::drawBitmapString(context::getBitmapFontSmall(), "\xC2\xA1 Select \xC2\xA4 Rescan \xC2\xA3 Other",
                              theme::getFooterTextColor(), 40, theme::getFooterY());
    char maxNetworks = 5;
    int yPos = (context::getBufferHeight() / 2) + theme::getCenterOffset() - maxNetworks * 40 + 90;
    char start = 0;
    if (this->uiState.networkList.nFoundNetworks > maxNetworks)
    {
        start = min(this->uiState.networkList.selectedNetwork, this->uiState.networkList.nFoundNetworks - maxNetworks);
    }
    signalQuality quality;
    int textWidth;
    int textHeight;
    for (char i = start; i < this->uiState.networkList.nFoundNetworks && i < start + maxNetworks; i++)
    {
        struct foundNetwork *network = &this->uiState.networkList.networks[i];
        drawing::measureBitmapString(context::getBitmapFontSmall(), (const char *)network->ssid, &textWidth,
                                     &textHeight);
        if (this->uiState.networkList.selectedNetwork == i)
        {
            component::panel(theme::getButtonInactiveHoverFillColor(), theme::getButtonInactiveHoverStrokeColor(), 193,
                             yPos, 322, 30);
            drawing::drawBitmapString(context::getBitmapFontSmall(), (const char *)network->ssid,
                                      theme::getButtonInactiveHoverTextColor(), 200,
                                      yPos + ((30 - textHeight) / 2) - 3);
        }
        else
        {
            component::panel(theme::getButtonInactiveFillColor(), theme::getButtonInactiveStrokeColor(), 193, yPos, 322,
                             30);
            drawing::drawBitmapString(context::getBitmapFontSmall(), (const char *)network->ssid,
                                      theme::getButtonInactiveTextColor(), 200, yPos + ((30 - textHeight) / 2) - 3);
        }
        if (network->signal < 40)
        {
            quality = sqBad;
        }
        else if (network->signal < 90)
        {
            quality = sqWeak;
        }
        else if (network->signal < 150)
        {
            quality = sqGood;
        }
        else
        {
            quality = sqExcellent;
        }
        switch (network->indicator)
        {
        case siWPA:
            this->drawSecurityIndicatorIcon(460, (float)yPos + 5.0f, 20.0f, 20.0f, siWPA);
            break;
        case siWEP64:
        case siWEP128:
            this->drawSecurityIndicatorIcon(460, (float)yPos + 5.0f, 20.0f, 20.0f, siWEP64);
            break;
        default:
            break;
        }
        this->drawSignalIndicatorIcon(485, (float)yPos + 5.0f, 20.0f, 20.0f, quality);
        yPos += 40;
    }
}

void wirelessAdapterSetupScene::renderConnecting()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Connecting to network", theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderConnectSucceeded()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Associated with the access point",
                                     theme::getTextColor(), horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderConnectFailed()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    const char *resultText;
    switch (this->uiState.connecting.response)
    {
    case creRejected:
    case creRejected2:
        resultText = "Connection rejected by the access point";
        break;
    case creRetry:
        resultText = "Association failed, please try again";
        break;
    case creTimeout:
        resultText = "Timed out, no response from the access point";
        break;
    default:
        resultText = "Connection failed";
        break;
    }
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), resultText, theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderNetworkConnect()
{
    drawing::drawBitmapString(context::getBitmapFontSmall(), "\xC2\xA4 Connect", theme::getFooterTextColor(), 40,
                              theme::getFooterY());
    int xPos = 40;
    int yPos = 88;
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Connect to a network", theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
    unsigned char currentFieldIndex = 0;
    xPos = 200;
    yPos += 40;
    component::splitButton(this->uiState.networkConnect.fieldIndex == currentFieldIndex++, false, "SSID", 150,
                           (const char *)this->uiState.networkConnect.ssid, xPos, yPos, 320, 30, true);
    yPos += 40;
    component::splitButton(this->uiState.networkConnect.fieldIndex == currentFieldIndex++, false,
                           this->uiState.networkConnect.modeList->getName(), 150,
                           this->uiState.networkConnect.modeList->getValueString(), xPos, yPos, 320, 30, true);
    yPos += 40;
    if (this->uiState.networkConnect.mode == comAdHoc)
    {
        component::splitButton(this->uiState.networkConnect.fieldIndex == currentFieldIndex++, false,
                               this->uiState.networkConnect.channelList->getName(), 150,
                               this->uiState.networkConnect.channelList->getValueString(), xPos, yPos, 320, 30, true);
        yPos += 40;
    }
    component::splitButton(this->uiState.networkConnect.fieldIndex == currentFieldIndex++, false,
                           this->uiState.networkConnect.securityType->getName(), 150,
                           this->uiState.networkConnect.securityType->getValueString(), xPos, yPos, 320, 30, true);
    yPos += 40;
    switch (this->uiState.networkConnect.securityType->getValue())
    {
    case nstNone:
        break;
    case nstWep64:
    case nstWep128:
    case nstWpaPsk: {
        const char maskedPassword[17] = {0};
        unsigned long passwordLength = min(16, strnlen((const char *)this->uiState.networkConnect.key, 64));
        memset((void *)maskedPassword, '*', passwordLength);
        component::splitButton(this->uiState.networkConnect.fieldIndex == currentFieldIndex++, false, "Password", 150,
                               (const char *)maskedPassword, xPos, yPos, 320, 30, true);
        yPos += 40;
        break;
    }
    }
}

void wirelessAdapterSetupScene::renderDetailsLoading()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    const char *loadingText = "Please wait";
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), loadingText, theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderDetails()
{
    int labelXPos = 40;
    int yPos = 88;
    int textWidth, textHeight;

    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Adapter:", theme::getTextColor(),
                                     horizAlignmentLeft, labelXPos, yPos, 100);
    drawing::measureBitmapString(context::getBitmapFontSmall(), (const char *)this->uiState.details.adapterName,
                                 &textWidth, &textHeight);
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), (const char *)this->uiState.details.adapterName,
                                     theme::getTextColor(), horizAlignmentRight,
                                     context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
    yPos += 30;

    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Firmware version:", theme::getTextColor(),
                                     horizAlignmentLeft, labelXPos, yPos, 100);
    drawing::measureBitmapString(context::getBitmapFontSmall(), (const char *)this->uiState.details.firmwareVersion,
                                 &textWidth, &textHeight);
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), (const char *)this->uiState.details.firmwareVersion,
                                     theme::getTextColor(), horizAlignmentRight,
                                     context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
    yPos += 30;

    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "MAC address:", theme::getTextColor(),
                                     horizAlignmentLeft, labelXPos, yPos, 100);
    drawing::measureBitmapString(context::getBitmapFontSmall(), (const char *)this->uiState.details.adapterMac,
                                 &textWidth, &textHeight);
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), (const char *)this->uiState.details.adapterMac,
                                     theme::getTextColor(), horizAlignmentRight,
                                     context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
    yPos += 30;

    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "State:", theme::getTextColor(), horizAlignmentLeft,
                                     labelXPos, yPos, 100);
    const char *state = "Unknown";
    switch (this->uiState.details.radioState)
    {
    case rsIdle:
        state = "Idle";
        break;
    case rsAssociated:
        state = "Associated";
        break;
    }
    drawing::measureBitmapString(context::getBitmapFontSmall(), state, &textWidth, &textHeight);
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), state, theme::getTextColor(), horizAlignmentRight,
                                     context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
    yPos += 30;

    if (memcmp(this->uiState.details.bssid, "00:00:00:00:00:00", 17) != 0)
    {
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "BSSID:", theme::getTextColor(),
                                         horizAlignmentLeft, labelXPos, yPos, 100);
        drawing::measureBitmapString(context::getBitmapFontSmall(), (const char *)this->uiState.details.bssid,
                                     &textWidth, &textHeight);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), (const char *)this->uiState.details.bssid,
                                         theme::getTextColor(), horizAlignmentRight,
                                         context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
        yPos += 30;

        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "SSID:", theme::getTextColor(),
                                         horizAlignmentLeft, labelXPos, yPos, 100);
        drawing::measureBitmapString(context::getBitmapFontSmall(), (const char *)this->uiState.details.ssid,
                                     &textWidth, &textHeight);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), (const char *)this->uiState.details.ssid,
                                         theme::getTextColor(), horizAlignmentRight,
                                         context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
        yPos += 30;

        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Channel:", theme::getTextColor(),
                                         horizAlignmentLeft, labelXPos, yPos, 100);
        char channel[2] = {0};
        sprintf(channel, "%d", this->uiState.details.channel);
        drawing::measureBitmapString(context::getBitmapFontSmall(), channel, &textWidth, &textHeight);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), channel, theme::getTextColor(),
                                         horizAlignmentRight, context::getBufferWidth() - 40 - textWidth, yPos,
                                         textWidth);
        yPos += 30;

        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Authentication type:", theme::getTextColor(),
                                         horizAlignmentLeft, labelXPos, yPos, 100);
        const char *authType = "Unknown";
        switch (this->uiState.details.authType)
        {
        case atOpenNetwork:
            authType = "Open";
            break;
        case atWep:
            authType = "WEP";
            break;
        case atWpaInfrastructure:
            authType = "WPA infrastructure";
            break;
        case atWpaOpen:
            authType = "WPA open";
            break; // wpa adhoc?
        }
        drawing::measureBitmapString(context::getBitmapFontSmall(), authType, &textWidth, &textHeight);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), authType, theme::getTextColor(),
                                         horizAlignmentRight, context::getBufferWidth() - 40 - textWidth, yPos,
                                         textWidth);
        yPos += 30;

        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Cipher:", theme::getTextColor(),
                                         horizAlignmentLeft, labelXPos, yPos, 100);
        const char *cipher = "Unknown";
        switch (this->uiState.details.cipher)
        {
        case cNone:
            cipher = "None";
            break;
        case cWep64:
            cipher = "WEP-64";
            break;
        case cWep128:
            cipher = "WEP-128";
            break;
        case cWpaCcmpAes:
            cipher = "WPA CCMP-AES";
            break;
        case cWpaTkip:
            cipher = "WPA TKIP";
            break;
        case cWpa2CcmpAes:
            cipher = "WPA2 CCMP-AES";
            break;
        }
        drawing::measureBitmapString(context::getBitmapFontSmall(), cipher, &textWidth, &textHeight);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), cipher, theme::getTextColor(),
                                         horizAlignmentRight, context::getBufferWidth() - 40 - textWidth, yPos,
                                         textWidth);
        yPos += 30;

        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "TX rate:", theme::getTextColor(),
                                         horizAlignmentLeft, labelXPos, yPos, 100);
        const char *txRate = "Unknown";
        switch (this->uiState.details.txRate)
        {
        case none:
            txRate = "0Mb/s";
            break;
        case mbps1:
            txRate = "1Mb/s";
            break;
        case mbps2:
            txRate = "2Mb/s";
            break;
        case mbps5_5:
            txRate = "5.5Mb/s";
            break;
        case mbps11:
            txRate = "11Mb/s";
            break;
        case mbps6:
            txRate = "6Mb/s";
            break;
        case mbps9:
            txRate = "9Mb/s";
            break;
        case mbps12:
            txRate = "12Mb/s";
            break;
        case mbps18:
            txRate = "18Mb/s";
            break;
        case mbps24:
            txRate = "24Mb/s";
            break;
        case mbps36:
            txRate = "36Mb/s";
            break;
        case mbps48:
            txRate = "48Mb/s";
            break;
        case mbps54:
            txRate = "54Mb/s";
            break;
        }
        drawing::measureBitmapString(context::getBitmapFontSmall(), txRate, &textWidth, &textHeight);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), txRate, theme::getTextColor(),
                                         horizAlignmentRight, context::getBufferWidth() - 40 - textWidth, yPos,
                                         textWidth);
        yPos += 30;
    }

    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Regulatory domain:", theme::getTextColor(),
                                     horizAlignmentLeft, labelXPos, yPos, 100);
    const char *regulatoryDomain = "Unknown";
    switch (this->uiState.details.regulatoryDomain)
    {
    case rdNorthAmerica:
        regulatoryDomain = "North America";
        break;
    case rdCanada:
        regulatoryDomain = "Canada";
        break;
    case rdEurope:
        regulatoryDomain = "Europe";
        break;
    case rdSpain:
        regulatoryDomain = "Spain";
        break;
    case rdFrance:
        regulatoryDomain = "France";
        break;
    case rdJapan:
    case rdJapanAll:
        regulatoryDomain = "Japan";
        break;
    case rdUnknown:
        regulatoryDomain = "Unknown";
        break;
    }
    drawing::measureBitmapString(context::getBitmapFontSmall(), regulatoryDomain, &textWidth, &textHeight);
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), regulatoryDomain, theme::getTextColor(),
                                     horizAlignmentRight, context::getBufferWidth() - 40 - textWidth, yPos, textWidth);
}

void wirelessAdapterSetupScene::renderFirmwareUpgrade()
{
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset() - 80;
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Sending firmware image", theme::getTextColor(),
                                     horizAlignmentCenter, 40, yPos, 640);
    yPos += 40;
    if (this->uiState.firmwareUpdate.bytesTotal > 0)
    {
        char progressText[64];
        int percent = (int)((float)this->uiState.firmwareUpdate.bytesSent /
                            (float)this->uiState.firmwareUpdate.bytesTotal * 100.0f);
        sprintf(progressText, "%d%%", percent);
        component::textPercentBox(progressText, false, false, horizAlignmentCenter, 40, yPos, 640, 28, false, percent,
                                  true);
        yPos += 40;
        char *bytesSentFmt = stringUtility::formatSize(this->uiState.firmwareUpdate.bytesSent);
        char *bytesTotalFmt = stringUtility::formatSize(this->uiState.firmwareUpdate.bytesTotal);
        sprintf(progressText, "%s / %s", bytesSentFmt, bytesTotalFmt);
        free(bytesSentFmt);
        free(bytesTotalFmt);
        drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), progressText, theme::getTextColor(),
                                         horizAlignmentCenter, 40, yPos, 640);
    }
}

void wirelessAdapterSetupScene::renderFirmwareUpgradeFinished()
{
    int xPos = 40;
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    const char *resultText;
    switch (this->uiState.firmwareUpdate.result)
    {
    case fwupgOk:
        resultText = "Firmware upgrade successful, please wait for the board to reboot. Don't turn off the console!";
        break;
    case fwupgUpgradeInProgress:
        resultText = "Failed, another upgrade is in progress";
        break;
    case fwupgNoUpgradeInProgress:
        resultText = "Failed, upgrade chunk was sent without an upgrade being in progress";
        break;
    case fwupgCouldntCreateTempFile:
        resultText = "Failed, couldn't create temp file";
        break;
    case fwupgNotEnoughFreeSpace:
        resultText = "Failed, not enough free space";
        break;
    case fwupgLengthMismatch:
        resultText = "Failed, transferred file's length is different, than expected";
        break;
    case fwupgChecksumMismatch:
        resultText = "Failed, transferred file's checksum doesn't match";
        break;
    case fwupgWriteError:
        resultText = "Failed, error writing file";
        break;
    case fwupgInvalidOrMalformedBinary:
        resultText = "Failed, malformed binary or it's built for a different board";
        break;
    case fwupgInternalError:
        resultText = "Internal error";
        break;
    default:
        resultText = "Unknown error";
    }
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), resultText, theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
}

void wirelessAdapterSetupScene::renderFactoryResetConfirm()
{
    drawing::drawBitmapString(context::getBitmapFontSmall(), "\xC2\xA1 Confirm", theme::getFooterTextColor(), 40,
                              theme::getFooterY());

    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(),
                                     "Are you sure you want to factory reset the router?", theme::getTextColor(),
                                     horizAlignmentCenter, 40, yPos, 640);
}

void wirelessAdapterSetupScene::renderRebootConfirm()
{
    drawing::drawBitmapString(context::getBitmapFontSmall(), "\xC2\xA1 Confirm", theme::getFooterTextColor(), 40,
                              theme::getFooterY());

    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Are you sure you want to reboot the router?",
                                     theme::getTextColor(), horizAlignmentCenter, 40, yPos, 640);
}

void wirelessAdapterSetupScene::renderDeviceRebooting()
{
    int yPos = context::getBufferHeight() / 2 + theme::getCenterOffset();
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Board is rebooting, please wait",
                                     theme::getTextColor(), horizAlignmentCenter, 40, yPos, 640);
}

void wirelessAdapterSetupScene::renderSettings()
{
    drawing::drawBitmapString(context::getBitmapFontSmall(), "\xC2\xB2\xC2\xB3 Change Value",
                              theme::getFooterTextColor(), 40, theme::getFooterY());
    int xPos = 40;
    int yPos = 88;
    drawing::drawBitmapStringAligned(context::getBitmapFontSmall(), "Adapter settings", theme::getTextColor(),
                                     horizAlignmentCenter, xPos, yPos, 640);
    xPos = 200;
    yPos += 40;
    component::splitButton(this->uiState.settings.fieldIndex == 0, false,
                           this->uiState.settings.xdkCompatibility->getName(), 150,
                           this->uiState.settings.xdkCompatibility->getValueString(), xPos, yPos, 320, 30, true);
    yPos += 40;
    component::splitButton(this->uiState.settings.fieldIndex == 1, false, this->uiState.settings.qosRate->getName(),
                           150, this->uiState.settings.qosRate->getValueString(), xPos, yPos, 320, 30, true);
}