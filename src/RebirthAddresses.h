#pragma once

#include <cstddef>
#include <cstdint>

// RVAs are relative to the main executable. Each Steam build has an independent
// address space. Only bindings used by the current runtime are listed.
namespace rebirth_addresses {

namespace steam104 {
inline constexpr std::size_t setPickerMemberBadge = 0x389AAA4;
inline constexpr std::size_t getListRow = 0x9C9E48;
inline constexpr std::size_t shopBuildSite = 0x3A51B37;
inline constexpr std::size_t addInventoryCurrency = 0x240DD50;
inline constexpr std::size_t shopReserveNamesSite = 0x3A4C6F1;
inline constexpr std::size_t shopSortSite = 0x3A4C7EE;
inline constexpr std::size_t shopIconSite = 0x3A4E1DA;
inline constexpr std::size_t shopIconRepeatSite = 0x3A4E857;
inline constexpr std::size_t shopDetailsSite = 0x3A38EC6;
inline constexpr std::size_t shopConfirmationSite = 0x3A39E76;
inline constexpr std::size_t shopStockSite = 0x3A4E095;
inline constexpr std::size_t shopStockRepeatSite = 0x3A4E65F;
inline constexpr std::size_t shopStockCheckoutSite = 0x3A51500;
inline constexpr std::size_t shopQuantitySlot = 0x5D44F78;
inline constexpr std::size_t shopAffordabilitySlot = 0x5D44F80;
inline constexpr std::size_t shopPurchaseSlot = 0x5D44F88;
inline constexpr std::size_t roomBuildSite = 0x3EC7BE7;
inline constexpr std::size_t roomSetupSite = 0x3EC7A8F;
inline constexpr std::size_t roomHighlightSite = 0x3EC7907;
inline constexpr std::size_t roomPressSite = 0x3EC77BB;
inline constexpr std::size_t roomAppendSite = 0x384DEE1;
inline constexpr std::size_t roomFocusSite = 0x384E07C;
inline constexpr std::size_t roomCanPressSite = 0x384D0ED;
inline constexpr std::size_t roomCommitSite = 0x384D383;
inline constexpr std::size_t roomFieldUpdateSite = 0x353D519;
inline constexpr std::size_t closeConfirmedMessageSite = 0x13FAC25;
inline constexpr std::size_t closeMessagePanel = 0x13F954C;
inline constexpr std::size_t setCostumeVariant = 0x3FF9B64;
inline constexpr std::size_t playerGameMode = 0x71C0F10;
inline constexpr std::size_t playerGameState = 0x939BD58;
inline constexpr std::size_t getEquippedCostumeSpec = 0x38425EC;
inline constexpr std::size_t findAccessorySource = 0x1233344;
inline constexpr std::size_t registerAccessorySource = 0x3FF11B4;
inline constexpr std::size_t mergeAccessoryEffects = 0x1232304;
inline constexpr std::size_t removeAccessoryEffects = 0x12328D8;
inline constexpr std::size_t setPickerScrollOffset = 0x10E5A3C;
inline constexpr std::size_t switchOutfitMemberPreviousSite = 0x3864565;
inline constexpr std::size_t switchOutfitMemberNextSite = 0x3864771;
inline constexpr std::size_t switchToPreviousPickerMember = 0x3868AD4;
inline constexpr std::size_t switchToNextPickerMember = 0x3868CC0;
inline constexpr std::size_t switchPickerMember = 0x3868BD0;
inline constexpr std::size_t commitShopPurchase = 0x3A45394;
inline constexpr std::size_t shopCheckAffordability = 0x3A43384;
inline constexpr std::size_t setShopPurchaseQuantity = 0x3A42E2C;
inline constexpr std::size_t getShopProductIcon = 0x3A4EC64;
inline constexpr std::size_t getShopProduct = 0x3A45704;
inline constexpr std::size_t showShopProductDetails = 0x3A50BFC;
inline constexpr std::size_t getCurrentShop = 0x39CC410;
inline constexpr std::size_t formatShopBuyConfirmation = 0x403F304;
inline constexpr std::size_t checkShopProductStock = 0x3A437D0;
inline constexpr std::size_t appendShopProductNames = 0x3A41EC8;
inline constexpr std::size_t buildShopProducts = 0x3A4C1D0;
inline constexpr std::size_t reserveShopProductNames = 0x93DFDC;
inline constexpr std::size_t lookupAccessoryEffects = 0xD26754;
inline constexpr std::size_t lookupShopCurrency = 0x16277D0;
inline constexpr std::size_t testChangingRoomOutfit = 0x3843E68;
inline constexpr std::size_t queueChangingRoomRefresh = 0x3853B1C;
inline constexpr std::size_t findChangingRoomBillboard = 0xF31A70;
inline constexpr std::size_t findNamedTextWidget = 0x803390;
inline constexpr std::size_t findNamedPanel = 0x803278;
inline constexpr std::size_t pressChangingRoomOutfit = 0x384D080;
inline constexpr std::size_t highlightChangingRoomRow = 0x384D41C;
inline constexpr std::size_t setupChangingRoomRow = 0x384D89C;
inline constexpr std::size_t buildChangingRoom = 0x384DBF0;

inline constexpr std::size_t battleApSite = 0x143D1D4;
inline constexpr std::size_t battleApTarget = 0x1426C28;
inline constexpr std::size_t battleStartEffectsSite = 0x12F7851;
inline constexpr std::size_t battleStartEffectsTarget = 0xFB1C88;
inline constexpr std::size_t mainMenuSpellsSite = 0x38AE8BC;
inline constexpr std::size_t mainMenuSpellsTarget = 0x40276D8;
inline constexpr std::size_t growBattleEffectsArray = 0x82DFE8;
inline constexpr std::size_t growSpellList = 0x83BC40;
inline constexpr std::size_t showRankUpNotice = 0x13B79EC;
inline constexpr std::size_t collectAbilitiesWithFitMateriaSite = 0x1029D8E;
inline constexpr std::size_t collectNativeAbilities = 0x1425F38;
inline constexpr std::size_t appendMateriaAbility = 0x18FD0F0;
inline constexpr std::size_t dispatchLinkedMateria = 0x10DA2D0;
inline constexpr std::size_t lookupMateria = 0x18E8058;

// Functions
inline constexpr std::size_t accumulateMateriaEffects = 0x18FA10C;
inline constexpr std::size_t accumulateMateriaSecondaryStats = 0x18F9678;
inline constexpr std::size_t accumulateMateriaStats = 0x18F94E0;
inline constexpr std::size_t allocateArmorStat = 0x10DA78C;
inline constexpr std::size_t backEquipmentPicker = 0x386DCDC;
inline constexpr std::size_t playWidgetAnimation = 0x13B8A90;
inline constexpr std::size_t calculateCharacterStats = 0x18FB9E4;
inline constexpr std::size_t constructMateriaRecord = 0x1428538;
inline constexpr std::size_t copyGameString = 0x9454D4;
inline constexpr std::size_t destroyString = 0x79F7F0;
inline constexpr std::size_t equipmentFindWidget = 0x122F3EC;
inline constexpr std::size_t equipmentMeasureCategory = 0x3E5C784;
inline constexpr std::size_t equipmentPressCategory = 0x386C0DC;
inline constexpr std::size_t equipmentPressPicker = 0x386CD10;
inline constexpr std::size_t equipmentRefreshCategories = 0x10E5A10;
inline constexpr std::size_t equipmentSelectCategory = 0x386C384;
inline constexpr std::size_t equipmentSelectPicker = 0x386D228;
inline constexpr std::size_t equipmentSetItemCount = 0x10EA154;
inline constexpr std::size_t equipmentSetScrollEnabled = 0x179F4E0;
inline constexpr std::size_t equipmentSetVisibleRows = 0x18089D8;
inline constexpr std::size_t equipmentSetWidgetOpacity = 0xA65F88;
inline constexpr std::size_t equipmentSetupCategory = 0x386C6D0;
inline constexpr std::size_t equipmentSetupPicker = 0x386D47C;
inline constexpr std::size_t findArmorStat = 0x18F910C;
inline constexpr std::size_t insertArmorStat = 0x18F9824;
inline constexpr std::size_t invalidateWidget = 0x96ECAC;
inline constexpr std::size_t loadGameObject = 0xD7179C;
inline constexpr std::size_t loadMateriaRecord = 0x1426FB8;
inline constexpr std::size_t localizationManagerStorage = 0x806940;
inline constexpr std::size_t mergeArmorStats = 0xFB19A8;
inline constexpr std::size_t mergeDerivedStats = 0x18F90C0;
inline constexpr std::size_t nameToString = 0x8F1144;
inline constexpr std::size_t oodleDecompress = 0x1C03A40;
inline constexpr std::size_t previewBaseline = 0x39DD5AC;
inline constexpr std::size_t previewConstruct = 0x402FEC0;
inline constexpr std::size_t previewCopy = 0x403A8A0;
inline constexpr std::size_t previewDestroy = 0x40307EC;
inline constexpr std::size_t previewDestroyRequest = 0xD23ED4;
inline constexpr std::size_t previewExportStats = 0x39E40A4;
inline constexpr std::size_t previewRecalculate = 0x143D848;
inline constexpr std::size_t refreshCharacterSelector = 0x387BDE4;
inline constexpr std::size_t refreshCostumeIcon = 0x1648DB8;
inline constexpr std::size_t selectIcon = 0x861E94;
inline constexpr std::size_t selectListItem = 0x1551E78;
inline constexpr std::size_t setCanvasOffsets = 0x8602DC;
inline constexpr std::size_t setOwnedPickerText = 0x98EAF4;
inline constexpr std::size_t setWidgetPivot = 0x138FA60;
inline constexpr std::size_t setupExpandedStatusRow = 0x397BBBC;
inline constexpr std::size_t setupStatusRow = 0x397FE74;
inline constexpr std::size_t zlibUncompress = 0x2FB570;

// Globals and vtables
inline constexpr std::size_t accessorySelectAnimationName = 0x91BE480;
inline constexpr std::size_t canvasSlotVtable = 0x57C10A8;
inline constexpr std::size_t constructName = 0x8DB3E4;
inline constexpr std::size_t skeletalMeshClassPointer = 0x933D008;
inline constexpr std::size_t statusLabelKeys = 0x91C6030;

// Hook call sites and slots
inline constexpr std::size_t activeFieldJobTickSite = 0xF7F572;
inline constexpr std::size_t backEquipmentPickerSite = 0x3861889;
inline constexpr std::size_t calculateStatsSite = 0x1029E41;
inline constexpr std::size_t classifyFieldChangeSite = 0xF7FF34;
inline constexpr std::size_t collectMateriaStatsSite = 0x1029885;
inline constexpr std::size_t equipmentMeasureCategorySlot = 0x6846078;
inline constexpr std::size_t equipmentPressCategorySite = 0x3EF7673;
inline constexpr std::size_t equipmentPressPickerSite = 0x3EF7A9F;
inline constexpr std::size_t equipmentRefreshCategoriesSite = 0x38717B1;
inline constexpr std::size_t equipmentSelectCategorySite = 0x3EF77BF;
inline constexpr std::size_t equipmentSelectPickerSite = 0x3EF7BEB;
inline constexpr std::size_t equipmentSetupCategorySite = 0x3EF7947;
inline constexpr std::size_t equipmentSetupPickerSite = 0x3EF7D73;
inline constexpr std::size_t fieldPlayerComparisonSite = 0xF802A3;
inline constexpr std::size_t menuTickSite = 0xA65185;
inline constexpr std::size_t mergeDerivedStatsSite = 0x18FBE86;
inline constexpr std::size_t nativeOutfitMountSite = 0x47240E1;
inline constexpr std::size_t newGameOptionsSite = 0x39645A0;
inline constexpr std::size_t partyActorSpawnSite = 0xA17CDB;
inline constexpr std::size_t queuedFieldJobTickSite = 0xF7F602;
inline constexpr std::size_t readSaveSite = 0xDDC0FF;
inline constexpr std::size_t refreshCharacterSelectorSite = 0x3871A36;
inline constexpr std::size_t setupExpandedStatusRowSite = 0x3FB36EF;
inline constexpr std::size_t setupStatusRowSite = 0x3FB4683;
inline constexpr std::size_t writeSaveSite = 0xDDC126;
inline constexpr std::size_t setLabelText = 0xE77B78;
inline constexpr std::size_t getCostumeVariant = 0x1532498;
inline constexpr std::size_t findCostumeVariant = 0x3843B74;
inline constexpr std::size_t getWorldFromObject = 0xB02308;
inline constexpr std::size_t setBillboardSoftImage = 0xC30564;
inline constexpr std::size_t initializeGameString = 0x9454D4;
inline constexpr std::size_t getDialogManager = 0x806940;
inline constexpr std::size_t getGil = 0xE02920;
inline constexpr std::size_t addGil = 0x3FF1698;
inline constexpr std::size_t testStoryFlag = 0x8BED98;
inline constexpr std::size_t testAcquisitionFlag = 0xF764C4;
inline constexpr std::size_t countInventoryItem = 0xD25868;
inline constexpr std::size_t showOptionDialog = 0x39E4834;
inline constexpr std::size_t growChangingRoomItems = 0x7DA0DC;
inline constexpr std::size_t findPreviewActor = 0xAA0EF0;
inline constexpr std::size_t findPreviewClass = 0xE2D610;
inline constexpr std::size_t getFieldWorld = 0x8878A8;
inline constexpr std::size_t getWidgetVisibility = 0x96F134;
inline constexpr std::size_t addCanvasChild = 0x4CD9910;
inline constexpr std::size_t createWidgetInWorld = 0xF59784;
inline constexpr std::size_t createWidgetObject = 0x2BB756C;
inline constexpr std::size_t setSlateScrollOffset = 0x48C90C4;
inline constexpr std::size_t getSlateScrollEnd = 0x48B5B54;
inline constexpr std::size_t setSlateBrushResource = 0xC2F69C;
inline constexpr std::size_t setSlateBrushTint = 0x1920828;
inline constexpr std::size_t refreshSlateBillboard = 0xC2F33C;
inline constexpr std::size_t refreshWidgetBillboard = 0xC2F564;
inline constexpr std::size_t sizeBoxSlotVtable = 0x57C1320;
inline constexpr std::size_t canvasSlotSynchronizePropertiesSlot = 0x278;
inline constexpr std::size_t widgetRemoveFromParentSlot = 0x290;
inline constexpr std::size_t equipmentKeyDown = 0x3861744;
inline constexpr std::size_t equipmentKeyDownSlot = 0x672F168;
inline constexpr std::size_t setInputHandled = 0x7C2454;
inline constexpr std::size_t isBattleActive = 0x8E242C;
inline constexpr std::size_t getPartyActor = 0xA31634;
inline constexpr std::size_t setPickerRowColor = 0xCD0178;
inline constexpr std::size_t getImageWidgetClass = 0x4CD1B24;
inline constexpr std::size_t getScrollBoxClass = 0x4CDD31C;
inline constexpr std::size_t setCanvasLayer = 0x85FF8C;
} // namespace steam104

namespace steam105 {
inline constexpr std::size_t setPickerMemberBadge = 0xB8A0E4;
inline constexpr std::size_t refreshCharacterSelectorSite = 0x960C86;
inline constexpr std::size_t refreshCharacterSelector = 0x95F3F4;
inline constexpr std::size_t widgetRemoveFromParentSlot = 0x298;

// Functions
inline constexpr std::size_t accumulateMateriaEffects = 0x11ADE6C;
inline constexpr std::size_t accumulateMateriaSecondaryStats = 0x11ADB70;
inline constexpr std::size_t accumulateMateriaStats = 0x11AD9D8;
inline constexpr std::size_t addCanvasChild = 0x4ABE218;
inline constexpr std::size_t addGil = 0x3D5C7A8;
inline constexpr std::size_t addInventoryCurrency = 0x2215BD4;
inline constexpr std::size_t allocateArmorStat = 0xE91A0C;
inline constexpr std::size_t appendMateriaAbility = 0x80266C;
inline constexpr std::size_t appendShopProductNames = 0x37867D4;
inline constexpr std::size_t assignGameString = 0x8D57CC;
inline constexpr std::size_t buildChangingRoom = 0x358F060;
inline constexpr std::size_t buildMainMenuSpells = 0x3D9A3B8;
inline constexpr std::size_t buildShopProducts = 0x3790F74;
inline constexpr std::size_t calculateCharacterStats = 0x801668;
inline constexpr std::size_t checkShopProductStock = 0x3788758;
inline constexpr std::size_t closeEquipmentPicker = 0x35A8CD0;
inline constexpr std::size_t closeMessagePanel = 0x87F9D4;
inline constexpr std::size_t collectBattleStartEffects = 0x139335C;
inline constexpr std::size_t collectNativeAbilities = 0xC97D04;
inline constexpr std::size_t commitChest = 0x3444D20;
inline constexpr std::size_t commitQuest = 0x3D9D390;
inline constexpr std::size_t commitShopPurchase = 0x378A3D4;
inline constexpr std::size_t constructMateriaRecord = 0x11AAFCC;
inline constexpr std::size_t countInventoryItem = 0x8424F0;
inline constexpr std::size_t createWidgetInWorld = 0x1107838;
inline constexpr std::size_t createWidgetObject = 0x284AB74;
inline constexpr std::size_t destroyString = 0x764EA8;
inline constexpr std::size_t dispatchLinkedMateria = 0x11D7B44;
inline constexpr std::size_t equipmentFindWidget = 0x804BDC;
inline constexpr std::size_t equipmentKeyDown = 0x17F1974;
inline constexpr std::size_t equipmentMeasureCategory = 0x3BCB7D8;
inline constexpr std::size_t equipmentPressCategory = 0x35A7798;
inline constexpr std::size_t equipmentPressPicker = 0x35A7CA4;
inline constexpr std::size_t equipmentRefreshCategories = 0x9703F0;
inline constexpr std::size_t equipmentSelectCategory = 0x190DEF4;
inline constexpr std::size_t equipmentSelectPicker = 0x35A8230;
inline constexpr std::size_t equipmentSetItemCount = 0x9703C4;
inline constexpr std::size_t equipmentSetScrollEnabled = 0xF581B4;
inline constexpr std::size_t equipmentSetVisibleRows = 0x10BB5D4;
inline constexpr std::size_t equipmentSetWidgetOpacity = 0xDCF2F4;
inline constexpr std::size_t equipmentSetupCategory = 0x1853E5C;
inline constexpr std::size_t equipmentSetupPicker = 0x35A8484;
inline constexpr std::size_t findAccessorySource = 0xC2C694;
inline constexpr std::size_t findArmorStat = 0x8025A4;
inline constexpr std::size_t findChangingRoomBillboard = 0x1400E58;
inline constexpr std::size_t findCostumeVariant = 0x35852DC;
inline constexpr std::size_t findNamedPanel = 0x88D464;
inline constexpr std::size_t findNamedTextWidget = 0x88D34C;
inline constexpr std::size_t findPreviewActor = 0x938014;
inline constexpr std::size_t findPreviewClass = 0xD92940;
inline constexpr std::size_t flushOutfitPackageLoads = 0x16B6DD8;
inline constexpr std::size_t formatShopBuyConfirmation = 0x3DB1090;
inline constexpr std::size_t getCanvasSlotClass = 0x13C4790;
inline constexpr std::size_t getCostumeVariant = 0xFFD394;
inline constexpr std::size_t getCurrentShop = 0x370C7E0;
inline constexpr std::size_t getDialogManager = 0x8A5B8C;
inline constexpr std::size_t getEquippedCostumeSpec = 0x3583CFC;
inline constexpr std::size_t getFieldWorld = 0x1987330;
inline constexpr std::size_t getGil = 0x8414B8;
inline constexpr std::size_t getImageWidgetClass = 0x4AB63D0;
inline constexpr std::size_t getListRow = 0x88D57C;
inline constexpr std::size_t getPartyActor = 0x9AE1E8;
inline constexpr std::size_t getScrollBoxClass = 0x4AC1C0C;
inline constexpr std::size_t getShopProduct = 0x378A7C4;
inline constexpr std::size_t getShopProductIcon = 0x3793F84;
inline constexpr std::size_t getSlateScrollEnd = 0x464655C;
inline constexpr std::size_t getWidgetVisibility = 0xB146A4;
inline constexpr std::size_t getWorldFromObject = 0xF97CCC;
inline constexpr std::size_t growNativeArray = 0x759D80;
inline constexpr std::size_t growSpellList = 0x764C30;
inline constexpr std::size_t highlightChangingRoomRow = 0x358E88C;
inline constexpr std::size_t initializeGameString = 0x8D5950;
inline constexpr std::size_t insertArmorStat = 0x1279210;
inline constexpr std::size_t invalidateWidget = 0xB12FA8;
inline constexpr std::size_t isBattleActive = 0x930D10;
inline constexpr std::size_t isObjectOfClass = 0x19581F0;
inline constexpr std::size_t loadGameObject = 0x134FEEC;
inline constexpr std::size_t loadMateriaRecord = 0x11AAC70;
inline constexpr std::size_t lookupAccessoryEffects = 0x7FF32C;
inline constexpr std::size_t lookupMateria = 0x9291CC;
inline constexpr std::size_t lookupShopCurrency = 0x117B058;
inline constexpr std::size_t makeSoftObjectPath = 0x7AD758;
inline constexpr std::size_t mergeAccessoryEffects = 0x95BE04;
inline constexpr std::size_t mergeArmorStats = 0x16D4F40;
inline constexpr std::size_t mergeDerivedStats = 0x8025FC;
inline constexpr std::size_t nameToString = 0x8305CC;
inline constexpr std::size_t oodleDecompress = 0x1CC0700;
inline constexpr std::size_t playWidgetAnimation = 0x110ABF0;
inline constexpr std::size_t pressChangingRoomOutfit = 0x358E4F0;
inline constexpr std::size_t previewBaseline = 0x12768D0;
inline constexpr std::size_t previewConstruct = 0x17907EC;
inline constexpr std::size_t previewCopy = 0x11ACB54;
inline constexpr std::size_t previewDestroy = 0x17907C8;
inline constexpr std::size_t previewDestroyRequest = 0xDAB118;
inline constexpr std::size_t previewExportStats = 0x178F058;
inline constexpr std::size_t previewRecalculate = 0xC2A770;
inline constexpr std::size_t queueChangingRoomRefresh = 0x35950FC;
inline constexpr std::size_t refreshCostumeIcon = 0xB8B2EC;
inline constexpr std::size_t refreshSlateBillboard = 0xDCC038;
inline constexpr std::size_t refreshWidgetBillboard = 0xDCC1BC;
inline constexpr std::size_t registerAccessorySource = 0x1278F64;
inline constexpr std::size_t removeAccessoryEffects = 0x181B644;
inline constexpr std::size_t reserveShopProductNames = 0x984404;
inline constexpr std::size_t selectIcon = 0x889F6C;
inline constexpr std::size_t selectListItem = 0xFE3AE8;
inline constexpr std::size_t setBillboardSoftImage = 0x7ADAC4;
inline constexpr std::size_t setCanvasLayer = 0x88AC54;
inline constexpr std::size_t setCanvasOffsets = 0x88A94C;
inline constexpr std::size_t setCostumeVariant = 0x3D64144;
inline constexpr std::size_t setEquipmentManualLabel = 0xE8B948;
inline constexpr std::size_t setInputHandled = 0xDD8BB4;
inline constexpr std::size_t setLabelText = 0xAFBEF8;
inline constexpr std::size_t setMaterialPackFallback = 0x3A8DA90;
inline constexpr std::size_t setPickerLayer = 0x1106A6C;
inline constexpr std::size_t setPickerRowColor = 0xE8E770;
inline constexpr std::size_t setPickerScrollOffset = 0x1100BAC;
inline constexpr std::size_t setShopPurchaseQuantity = 0x3787738;
inline constexpr std::size_t setSlateBrushResource = 0xDCBFA8;
inline constexpr std::size_t setSlateBrushTint = 0x27B50DC;
inline constexpr std::size_t setSlateScrollOffset = 0x4659D54;
inline constexpr std::size_t setWidgetPivot = 0x158920C;
inline constexpr std::size_t setupChangingRoomRow = 0x358ED0C;
inline constexpr std::size_t setupExpandedStatusRow = 0x36B8138;
inline constexpr std::size_t setupStatusRow = 0xB8A59C;
inline constexpr std::size_t shopCheckAffordability = 0x378830C;
inline constexpr std::size_t showOptionDialog = 0x37233BC;
inline constexpr std::size_t showOutfitMessage = 0x371648C;
inline constexpr std::size_t showPickupNotice = 0x15337B0;
inline constexpr std::size_t showRankUpNotice = 0x1533820;
inline constexpr std::size_t showShopProductDetails = 0x3795E3C;
inline constexpr std::size_t switchPickerMember = 0x35A437C;
inline constexpr std::size_t switchToNextPickerMember = 0x35A4470;
inline constexpr std::size_t switchToPreviousPickerMember = 0x35A4280;
inline constexpr std::size_t testAcquisitionFlag = 0xFEC678;
inline constexpr std::size_t testChangingRoomOutfit = 0x35855D0;
inline constexpr std::size_t testStoryFlag = 0x92B5C8;

// Globals and vtables
inline constexpr std::size_t accessorySelectAnimationName = 0x8FF6500;
inline constexpr std::size_t canvasSlotVtable = 0x55EB048;
inline constexpr std::size_t constructName = 0x902B1C;
inline constexpr std::size_t contentMountManager = 0x9193760;
inline constexpr std::size_t fieldManager = 0x91D8468;
inline constexpr std::size_t localizationManager = 0x9186158;
inline constexpr std::size_t platformFileManager = 0x918E6C8;
inline constexpr std::size_t platformFileGetLowerLevelSlot = 0x58;
inline constexpr std::size_t platformFileGetNameSlot = 0x68;
inline constexpr std::size_t playerGameMode = 0x6FF46A0;
inline constexpr std::size_t playerGameState = 0x91D8580;
inline constexpr std::size_t pluginManagerReady = 0x9193818;
inline constexpr std::size_t previewActorGroup = 0x901BAD8;
inline constexpr std::size_t removeInputKey = 0x907E048;
inline constexpr std::size_t sizeBoxSlotVtable = 0x55EB2D0;
inline constexpr std::size_t skeletalMeshClassPointer = 0x9179590;
inline constexpr std::size_t statusLabelKeys = 0x8FFE0B0;

// Hook call sites and slots
inline constexpr std::size_t appendChangingRoomOutfitsSite = 0x358F351;
inline constexpr std::size_t appendFitsToShopProductsSite = 0x3791495;
inline constexpr std::size_t applyBattleApWithFitsSite = 0x1277FE8;
inline constexpr std::size_t backOutfitListSite = 0x17F1AC7;
inline constexpr std::size_t buildChangingRoomSite = 0x3C35DE3;
inline constexpr std::size_t buildMainMenuSpellsWithFitsSite = 0x35D7B4B;
inline constexpr std::size_t buildShopProductsSite = 0x3796D83;
inline constexpr std::size_t calculateCharacterStatsWithFitsSite = 0xC2C040;
inline constexpr std::size_t canPressChangingRoomOutfitSite = 0x358E55D;
inline constexpr std::size_t classifyFieldOutfitChangeSite = 0x110EC1D;
inline constexpr std::size_t closeConfirmedMessageSite = 0x87FD4D;
inline constexpr std::size_t collectAbilitiesWithFitMateriaSite = 0xC2BF8D;
inline constexpr std::size_t collectBattleStartEffectsWithFitsSite = 0xB75F49;
inline constexpr std::size_t collectStatsWithFitMateriaSite = 0xC2BA80;
inline constexpr std::size_t commitChangingRoomVariantSite = 0x358E7F3;
inline constexpr std::size_t commitChestWithOutfitNotificationSite = 0x3164870;
inline constexpr std::size_t commitQuestWithOutfitNotificationSite = 0x3DA1245;
inline constexpr std::size_t canvasSlotSynchronizePropertiesSlot = 0x280;
inline constexpr std::size_t equipmentKeyDownSlot = 0x5671878;
inline constexpr std::size_t equipmentMeasureCategorySlot = 0x66D29F8;
inline constexpr std::size_t equipmentPressCategorySite = 0x3C64A7B;
inline constexpr std::size_t equipmentPressPickerSite = 0x3C64BC7;
inline constexpr std::size_t equipmentRefreshCategoriesSite = 0x17F1369;
inline constexpr std::size_t equipmentSelectCategorySite = 0x190DE23;
inline constexpr std::size_t equipmentSelectPickerSite = 0x3C64D13;
inline constexpr std::size_t equipmentSetupCategorySite = 0x1853DA0;
inline constexpr std::size_t equipmentSetupPickerSite = 0x3C64E9B;
inline constexpr std::size_t fieldOutfitRebuildComparisonSite = 0x110EFEA;
inline constexpr std::size_t focusChangingRoomOutfitSite = 0x358F4EE;
inline constexpr std::size_t formatShopBuyConfirmationSite = 0x377E4A7;
inline constexpr std::size_t highlightChangingRoomOutfitSite = 0x3C35B03;
inline constexpr std::size_t identifyPickupArtworkSite = 0x11290C5;
inline constexpr std::size_t loadWithShopOwnershipSite = 0x1351751;
inline constexpr std::size_t mergeFitDerivedStatsSite = 0x801B0A;
inline constexpr std::size_t mountLooseStockOutfitSite = 0x4BADAC9;
inline constexpr std::size_t nativeOutfitMountSite = 0x449E4E1;
inline constexpr std::size_t openNewGameOptionsSite = 0x369E95D;
inline constexpr std::size_t pressChangingRoomOutfitSite = 0x3C359B7;
inline constexpr std::size_t pumpGameMessagesSite = 0xDD5FED;
inline constexpr std::size_t renderShopProductDetailsSite = 0x377D52A;
inline constexpr std::size_t saveWithShopOwnershipSite = 0x1351778;
inline constexpr std::size_t setEquipmentManualTextSite = 0x35EDDD2;
inline constexpr std::size_t setPickupArtworkSite = 0x11290D6;
inline constexpr std::size_t setupChangingRoomOutfitSite = 0x3C35C8B;
inline constexpr std::size_t setupExpandedStatusRowSite = 0x3D1E1D7;
inline constexpr std::size_t setupStatusRowSite = 0xB8A4E0;
inline constexpr std::size_t shopCanAffordProductSite = 0x37933B5;
inline constexpr std::size_t shopCanAffordProductSite2 = 0x379397F;
inline constexpr std::size_t shopCanAffordProductSite3 = 0x379674C;
inline constexpr std::size_t shopCheckAffordabilitySlot = 0x5BA98D0;
inline constexpr std::size_t shopCommitPurchaseSlot = 0x5BA98D8;
inline constexpr std::size_t shopProductIconSite = 0x37934FA;
inline constexpr std::size_t shopProductIconSite2 = 0x3793B77;
inline constexpr std::size_t shopSetQuantitySlot = 0x5BA98C8;
inline constexpr std::size_t sortShopProductsForDisplaySite = 0x3791592;
inline constexpr std::size_t spawnPartyActorSite = 0x109D94F;
inline constexpr std::size_t switchOutfitMemberSite = 0x17F4C1D;
inline constexpr std::size_t switchOutfitMemberSite2 = 0x17F4E80;
inline constexpr std::size_t tickFieldOutfitJobSite = 0x110E236;
inline constexpr std::size_t tickFieldOutfitJobSite2 = 0x110E2D2;
inline constexpr std::size_t tickMenuPreviewSite = 0xDCE55D;
inline constexpr std::size_t updateFieldAfterChangingRoomSite = 0x326C415;
} // namespace steam105

struct EquipmentCall {
    std::size_t site;
    std::size_t target;
};

struct EquipmentRuntime {
    EquipmentCall setupCategory;
    EquipmentCall selectCategory;
    EquipmentCall pressCategory;
    EquipmentCall refreshCategories;
    EquipmentCall setupPicker;
    EquipmentCall selectPicker;
    EquipmentCall pressPicker;
    std::size_t setScrollEnabled;
    std::size_t setVisibleRows;
    std::size_t setItemCount;
    std::size_t measureCategorySlot;
    std::size_t measureCategory;
    std::size_t setWidgetOpacity;
    std::size_t findWidget;
};

inline constexpr EquipmentRuntime kEquipment105{
    {steam105::equipmentSetupCategorySite, steam105::equipmentSetupCategory}, {steam105::equipmentSelectCategorySite, steam105::equipmentSelectCategory}, {steam105::equipmentPressCategorySite, steam105::equipmentPressCategory},
    {steam105::equipmentRefreshCategoriesSite, steam105::equipmentRefreshCategories}, {steam105::equipmentSetupPickerSite, steam105::equipmentSetupPicker}, {steam105::equipmentSelectPickerSite, steam105::equipmentSelectPicker},
    {steam105::equipmentPressPickerSite, steam105::equipmentPressPicker}, steam105::equipmentSetScrollEnabled, steam105::equipmentSetVisibleRows, steam105::equipmentSetItemCount,
    steam105::equipmentMeasureCategorySlot, steam105::equipmentMeasureCategory, steam105::equipmentSetWidgetOpacity, steam105::equipmentFindWidget,
};

inline constexpr EquipmentRuntime kEquipment104{
    {steam104::equipmentSetupCategorySite, steam104::equipmentSetupCategory}, {steam104::equipmentSelectCategorySite, steam104::equipmentSelectCategory}, {steam104::equipmentPressCategorySite, steam104::equipmentPressCategory},
    {steam104::equipmentRefreshCategoriesSite, steam104::equipmentRefreshCategories}, {steam104::equipmentSetupPickerSite, steam104::equipmentSetupPicker}, {steam104::equipmentSelectPickerSite, steam104::equipmentSelectPicker},
    {steam104::equipmentPressPickerSite, steam104::equipmentPressPicker}, steam104::equipmentSetScrollEnabled, steam104::equipmentSetVisibleRows, steam104::equipmentSetItemCount,
    steam104::equipmentMeasureCategorySlot, steam104::equipmentMeasureCategory, steam104::equipmentSetWidgetOpacity, steam104::equipmentFindWidget,
};

template<class Function>
struct NativeFunctionAddress {
    std::size_t rva;

    Function Resolve(const std::byte* imageBase) const {
        return reinterpret_cast<Function>(imageBase + rva);
    }
};

struct FitNativeBindings {
    NativeFunctionAddress<void(*)(void*, void*)> setWeakObject;
    NativeFunctionAddress<void*(*)(void*)> resolveWeakObject;
    NativeFunctionAddress<void*(*)(void*, void*, const void*, const void*, const void*)> spawnPartyActor;
    NativeFunctionAddress<void(*)(void*, void*)> tickFieldOutfitJob;
    NativeFunctionAddress<std::uint8_t(*)(void*)> classifyFieldOutfitChange;
    NativeFunctionAddress<std::uint8_t(*)()> getFieldPlayer;
    NativeFunctionAddress<void(*)(std::uint8_t)> requestFieldUpdate;
    NativeFunctionAddress<void(*)(void*)> writeSave;
    NativeFunctionAddress<void(*)(void*)> readSave;
    NativeFunctionAddress<void(*)(void*)> openNewGameOptions;
    NativeFunctionAddress<void(*)(void*)> tickMenuPreview;
    NativeFunctionAddress<void*(*)(std::uint8_t)> getMenuWorld;
    NativeFunctionAddress<int(*)(std::uint64_t)> removeMenuActor;
    NativeFunctionAddress<std::uint8_t(*)(void*, const float*, const float*, std::uint8_t, void*, std::uint8_t)> placeMenuActor;
};

// Named members keep each executable address tied to its operation.
inline constexpr auto kFitNative104 = [] {
    FitNativeBindings bindings{};
    bindings.setWeakObject = {0x19058B4};
    bindings.resolveWeakObject = {0x1905998};
    bindings.spawnPartyActor = {0x84E8B8};
    bindings.tickFieldOutfitJob = {0xF7F628};
    bindings.classifyFieldOutfitChange = {0xF7EFD4};
    bindings.getFieldPlayer = {0x8070C4};
    bindings.requestFieldUpdate = {0x15FD7F8};
    bindings.writeSave = {0xDDB4B0};
    bindings.readSave = {0xDDAE00};
    bindings.openNewGameOptions = {0x3966554};
    bindings.tickMenuPreview = {0x10EE3B0};
    bindings.getMenuWorld = {0xC94784};
    bindings.removeMenuActor = {0x167DC34};
    bindings.placeMenuActor = {0x4E15038};
    return bindings;
}();

inline constexpr auto kFitNative105 = [] {
    FitNativeBindings bindings{};
    bindings.setWeakObject = {0x834850};
    bindings.resolveWeakObject = {0x8349FC};
    bindings.spawnPartyActor = {0x141918C};
    bindings.tickFieldOutfitJob = {0x110E2F0};
    bindings.classifyFieldOutfitChange = {0x110F800};
    bindings.getFieldPlayer = {0x92E134};
    bindings.requestFieldUpdate = {0x18BCA8C};
    bindings.writeSave = {0x1351BD0};
    bindings.readSave = {0x1352044};
    bindings.openNewGameOptions = {0x36A089C};
    bindings.tickMenuPreview = {0x1168E54};
    bindings.getMenuWorld = {0xF99588};
    bindings.removeMenuActor = {0xD94BDC};
    bindings.placeMenuActor = {0x4C0ECA0};
    return bindings;
}();

// The Epic Games Store 1.005 copy, through the FFVII Rebirth address map (AddressMap.cpp).
// BindAddressMap checks every steam105 address on the running 1.005 copy; MapRva then gives
// a steam105 RVA's place there. Steam passes through unchanged.
bool BindAddressMap(void (*log)(const char*));
struct MissingEpicBinding {};
std::size_t MapRva(std::size_t rva);

} // namespace rebirth_addresses
