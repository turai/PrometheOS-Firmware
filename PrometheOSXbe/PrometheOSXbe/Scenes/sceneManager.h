#pragma once

#include "scene.h"

#include <xtl.h>

#include "../utils.h"

enum sceneItemEnum {
    sceneItemGenericScene,
    sceneItemMainScene,
    sceneItemSystemScene,
    sceneItemSettingsScene,
    sceneItemUtilitiesScene,
    sceneItemBankManagementScene,
    sceneItemEepromToolsScene,
    sceneItemDateTimeScene,
    sceneItemFlashFlowScene,
    sceneItemRemoveScene,
    sceneItemEditFlowScene,
    sceneItemSystemInfoScene,
    sceneItemSystemInfoSceneConsole,
    sceneItemSystemInfoSceneStorage,
    sceneItemSystemInfoSceneAudio,
    sceneItemSystemInfoSceneVideo,
    sceneItemSystemInfoSceneModchip,
    sceneItemSystemInfoSceneAbout,
    sceneItemVideoSettingsScene,
    sceneItemAudioSettingsScene,
    sceneItemRegionSettingsScene,
    sceneItemNetworkSettingsScene,
    sceneItemHddUnlockScene,
    sceneItemBackupEepromScene,
    sceneItemRestoreEepromScene,
    sceneItemRemoveParentalControlScene,
    sceneItemFlashToolsScene,
    sceneItemPrometheOsSettingsScene,
    sceneItemSkinSelectionScene,
    sceneItemSoundPackSelectionScene,
    sceneItemSnakeScene,
    sceneItemInvadersScene,
    sceneItemLaunchScene,
    sceneItemAutoBootScene,
    sceneItemGeneralOptionsScene,
    sceneItemBootOptionsScene,
    sceneItemAudioVideoOptionsScene,
    sceneItemLcdOptionsScene,
    sceneItemLedOptionsScene,
    sceneItemMiscellaneousOptionsScene,
    sceneItemFlashUpdateFlowScene,
    sceneItemFlashBackupScene,
    sceneItemFlashUpdateRecoveryFlowScene,
    sceneItemFlashBackupRecoveryScene,
    sceneItemPrometheOsThemesScene,
    sceneItemAVSettingsScene,
    sceneItemHddPasswordScene,
    sceneItemGamesScene,
    sceneItemCerbiosIniEditorScene,
    sceneItemFormatDriveOptionsScene,
    sceneItemFormatDrivePrimaryScene,
    sceneItemFormatDriveSecondaryScene,
    sceneItemLauncherFlowScene,
    sceneItemDlcSignerScene,
    sceneItemHexPadScene,
    sceneItemKeyboardScene,
    sceneItemFrontLedSelectorScene,
    sceneItemXecuter4SettingsScene,
	sceneItemWirelessAdapterSetup,
    sceneItemXDONLockout,
};

typedef void (*SceneOnClosingCallback)(sceneResult result, void* context, scene* scene);

typedef struct sceneContainer {
    sceneItemEnum sceneItem;
    class scene* scene;
    char* description;
    void* context;
    SceneOnClosingCallback onSceneClosingCallback;

    sceneContainer(sceneItemEnum sceneItem, class scene* scene, const char* description, void* context = NULL,
        SceneOnClosingCallback onSceneClosingCallback = NULL) {
        this->sceneItem = sceneItem;
        this->scene = scene;
        this->description = strdup(description);
        this->context = context;
        this->onSceneClosingCallback = onSceneClosingCallback;
    }

    ~sceneContainer() {
        delete (this->scene);
        free(this->description);
    }

} sceneContainer;

class sceneManager {
  public:
  	static void lock();
	static void unlock();
    static scene* getScene();
    static sceneItemEnum getSceneItem();
    static void pushScene(sceneItemEnum sceneItem);
    static void pushScene(sceneContainer* container);
    static void popScene(sceneResult result = sceneResultNone);
    static void forceScene(sceneItemEnum forcedSceneItem);
	static sceneItemEnum currentForcedScene();
	static void removeForcedScene();
  private:
    static void addScene(sceneContainer* sceneContainer);
};
