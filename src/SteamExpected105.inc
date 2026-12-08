// Instruction signatures verified against Steam 1.005. The reference RVAs key existing
// callers. Runtime lookup uses the signature and, where supplied, the offset within it.
// Branch displacements, RIP-relative operands and 64-bit immediates are masked.
{0x759D80, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 63 79 08 48 8B D9 33 F6 8D 48 E4 48 8B D7 39 73 0C 0F 85 ?? ?? ?? ?? 48 3B D1 48 0F 47 CA 4C 8B 0D ?? ?? ?? ?? 48 C1 E1 03"},  // growNativeArray
{0x764C30, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 F6 48 63 DA 48 8B F9 85 D2 74 ?? 48 8B 0D ?? ?? ?? ?? 4C 8B CB 49 C1 E1 03 48 85 C9 74 ?? 48 8B 01 4C 8B 50 38 48 8D 05 ?? ?? ?? ?? 4C 3B D0 0F 85 ?? ?? ?? ?? 49 81 F9 00 00 02 00 77 ?? 49 8D 41 0F 48 C1 E8 04 48 8D 15 ?? ?? ?? ?? 8D 4E 49 0F B6 84 10 60 07 10 09 2B C8 44 0F B7 8C 4A A0 84 F3 08 49 C1 E1 04 49 C1 E9 03 B8 FF FF FF 7F 41 3B D9 44 0F 4F C8 41 8B D9 3B 5F 0C 74 ?? 89 5F 0C 48 8B 0F 48 85 C9 75 ??"},  // growSpellList
{0x764EA8, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 09 48 85 C9 75 ?? 48 83 C4 28 C3 48 83 C4 28 E9 ?? ?? ?? ?? CC B8 28 00 00 00"},  // destroyString
{0x7AD758, "40 53 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 C0 48 8B D9 48 89 01 48 89 41 08 48 89 41 10 48 8B 02"},  // makeSoftObjectPath
{0x7ADAC4, "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D 68 A1 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C 8B FA 48 8D B1 08 01 00 00"},  // setBillboardSoftImage
{0x7FF32C, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 C0 48 8B D9 48 89 41 08 88 41 18 48 89 44 24 30 48 89 41 10 48 8D 05 ?? ?? ?? ?? 48 89 01 E8 ?? ?? ?? ?? 48 8B C3 48 83 C4 20 5B C3 40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 C0 4C 8D 4C 24 30 48 8B D9 88 44 24 30 48 8D 0D ?? ?? ?? ?? 48 89 44 24 40 4C 8D 44 24 40 E8 ?? ?? ?? ?? 48 89 43 08 8A 44 24 30 88 43 18 48 8B 44 24 40 48 89 43 10 48 83 C4 20 5B C3 CC CC CC 48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 F6 48 63 DA 48 8B F9 85 D2 74 ??"},  // lookupAccessoryEffects
{0x801668, "48 89 5C 24 20 88 54 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 00 FD FF FF"},  // calculateCharacterStats
{0x801B0A, "E8 ?? ?? ?? ?? C5 7A 10 0D ?? ?? ?? ?? 8B 8B 98 00 00 00"},  // mergeFitDerivedStatsSite
{0x8025A4, "8B 41 08 4C 8B D2 45 0F B6 D8 3B 41 34 74 ?? 4C 8B 49 40 48 8D 41 38 48 63 51 48 4D 85 C9 4C 0F 44 C8 48 FF CA 49 23 D3 41 8B 04 91 83 F8 FF 74 ?? 4C 8B 01 48 63 D0 48 C1 E2 06 46 38 1C 02 74 ?? 42 8B 44 02 38 EB ?? 41 C7 02 FF FF FF FF"},  // findArmorStat
{0x8025FC, "C5 FC 10 01 C5 FC 11 02 C5 FC 10 49 20 C5 FC 11 4A 20 C5 FC 10 41 40"},  // mergeDerivedStats
{0x80266C, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 54 24 10 55 53 56"},  // appendMateriaAbility
{0x804BDC, "B8 48 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 89 D8 01 00 00"},  // equipmentFindWidget
{0x8305CC, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 41 56 41 57 48 8B EC B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 45 33 FF 48 8B DA"},  // nameToString
{0x834850, "48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B F1 48 85 D2"},  // setWeakObject
{0x8349FC, "44 8B 49 04 45 33 C0 45 85 C9 74 ?? 8B 01 85 C0 78 ?? 3B 05 ?? ?? ?? ?? 7D ?? 99 B9 00 00 01 00 F7 F9 48 63 C8 48 63 C2 48 8D 14 40 48 8B 05 ?? ?? ?? ?? 48 8B 0C C8 48 8D 04 D1 48 85 C0 74 ?? 44 39 48 10 75 ?? F7 40 08 00 00 00 10 75 ?? F7 40 08 00 00 00 20 75 ?? 4C 8B 00"},  // resolveWeakObject
{0x8414B8, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 33 DB"},  // getGil
{0x8424F0, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 85 C0 74 ?? 48 83 B8 A0 04 00 00 00"},  // countInventoryItem
{0x87F9D4, "48 89 5C 24 10 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 8B 89 C8 03 00 00"},  // closeMessagePanel
{0x87FD4D, "E8 ?? ?? ?? ?? 39 9F E0 03 00 00"},  // closeConfirmedMessageSite
{0x889F6C, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 89 91 3C 01 00 00 48 8B 89 60 01 00 00"},  // selectIcon
{0x88A94C, "B8 58 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 10 02 C5 FA 7F 41 38 48 8B 49 70"},  // setCanvasOffsets
{0x88AC54, "B8 48 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 89 51 64 48 8B 49 70"},  // setCanvasLayer
{0x88D57C, "48 89 5C 24 10 48 89 74 24 18 57 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B B9 C8 08 00 00"},  // getListRow
{0x8A5B8C, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 65 48 8B 04 25 58 00 00 00 B9 68 02 00 00 48 8B 00 8B 04 01 39 05 ?? ?? ?? ?? 0F 8F ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 83 C4 28 C3 CC CC CC 48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 B8 20 00 00 00 E8 ?? ?? ?? ??"},  // getDialogManager
{0x8D57CC, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 48 3B CA 74 ?? 48 63 7A 08 48 8B 32 44 8B 41 0C 89 79 08 85 FF 75 ?? 45 85 C0 75 ?? 89 79 0C 48 8B 74 24 38 48 8B C3 48 8B 5C 24 30 48 83 C4 20 5F C3 8B D7 E8 ?? ?? ?? ?? 48 8B 0B 4C 8B C7 4D 03 C0"},  // assignGameString
{0x8D5950, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 C7 01 00 00 00 00 48 8B D9 48 63 7A 08 48 8B 32 89 79 08 85 FF 75 ?? 89 79 0C 48 8B 74 24 38 48 8B C3 48 8B 5C 24 30 48 83 C4 20 5F C3 45 33 C0 8B D7 E8 ?? ?? ?? ?? 48 8B 0B 4C 8B C7 4D 03 C0"},  // initializeGameString
{0x902B1C, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 89 54 24 20"},  // constructName
{0x92B5C8, "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 19 48 8D 35 ?? ?? ?? ??"},  // testStoryFlag
{0x92E134, "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 ?? 8A 80 50 01 00 00"},  // getFieldPlayer
{0x930D10, "48 8B 05 ?? ?? ?? ?? 33 C9 38 88 00 03 00 00"},  // isBattleActive
{0x938014, "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D A8 08 FE FF FF B8 D0 02 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 C0 01 00 00 45 33 FF 45 0F B6 E0 3B 0D ?? ?? ?? ?? 48 8B FA 48 8B D9 48 89 4C 24 38 45 8D 6F 01 0F 84 ?? ?? ?? ?? 48 3B 0D ?? ?? ?? ?? 0F 84 ?? ?? ?? ?? 44 8B F1 0F B7 F1 41 C1 EE 10 E8 ?? ?? ?? ?? 8D 14 B5 00 00 00 00 4E 8B 4C F0 10 4C 03 CA 45 84 69 04 0F 85 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 4D 8B DD 4C 2B CA 48 8D 35 ?? ?? ?? ?? 45 0F B6 44 11 06 44 0F B6 12 49 03 D5"},  // findPreviewActor
{0x95BE04, "48 89 5C 24 08 44 88 4C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9"},  // mergeAccessoryEffects
{0x95F3F4, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 81 F0 04 00 00"},  // refreshCharacterSelector
{0x960C86, "E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 45 33 C0 40 8A D7"},  // refreshCharacterSelectorSite
{0x9703C4, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 89 91 38 08 00 00"},  // equipmentSetItemCount
{0x9703F0, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 89 C8 08 00 00 48 85 C9 74 ?? 48 8B 89 A8 03 00 00 E8 ?? ?? ?? ?? 48 83 C4 28 C3 CC CC 48 89 5C 24 08"},  // equipmentRefreshCategories
{0x984404, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C7 41 08 00 00 00 00 39 51 0C 75 ?? 48 83 C4 28 C3 48 83 C4 28 E9 ?? ?? ?? ?? CC CC CC CC CC 48 8D 05 ?? ?? ?? ??"},  // reserveShopProductNames
{0x9AE1E8, "4C 8B 05 ?? ?? ?? ?? 44 0F B6 C9"},  // getPartyActor
{0xAFBEF8, "48 89 5C 24 08 57 B8 50 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B F9 48 8D 05 ?? ?? ?? ?? 48 81 C1 28 01 00 00"},  // setLabelText
{0xB12FA8, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8D 6C 24 A0 B8 60 01 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 B4 24 50 01 00 00 C5 F8 29 BC 24 40 01 00 00 C5 78 29 84 24 30 01 00 00 C5 78 29 8C 24 20 01 00 00 C5 78 29 94 24 10 01 00 00 C5 78 29 9C 24 00 01 00 00 C5 78 29 A4 24 F0 00 00 00 C5 78 29 AC 24 E0 00 00 00 C5 78 29 B4 24 D0 00 00 00 C5 78 29 BC 24 C0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 B0 45 33 ED 48 8B F9"},  // invalidateWidget
{0xB146A4, "48 89 5C 24 10 48 89 74 24 18 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 83 B9 E8 00 00 00 00 48 8B F1"},  // getWidgetVisibility
{0xB75F49, "E8 ?? ?? ?? ?? 8B FD 85 FF"},  // collectBattleStartEffectsWithFitsSite
{0xB8A0E4, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 41 8A E9 41 8A F0"},  // setPickerMemberBadge
{0xB8A4E0, "E8 ?? ?? ?? ?? 48 8B 5C 24 50 48 8B 74 24 60 48 8B 7C 24 68 48 83 C4 30 41 5F 41 5E 5D C3 48 8B 53 18 4C 8D 45 28 E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 0F B6 02 4C 8D 0D ?? ?? ?? ?? 48 FF C2 48 89 53 20 4D 8B 0C C1 48 8D 05 ?? ?? ?? ?? 4C 3B C8 74 ?? 48 8B 4B 18 4C 8D 45 F0 48 8B D3 41 FF D1 EB ?? 45 8B 4A 38 4C 8B C2 48 8D 55 F0 49 8B CA 41 FF 93 B8 00 00 00 E9 ?? ?? ?? ?? 8A 0A 48 8D 42 01 48 89 43 20 88 4D F0 E9 ?? ?? ?? ?? 48 8B 43 78 EB ?? 48 8B 40 10 4C 39 10 75 ?? 48 8B 40 08 48 89 43 38 E9 ?? ?? ?? ?? 4C 8B C2 49 8B CA 48 8D 55 F0 FF D0 E9 ?? ?? ?? ?? CC CC 48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 55 41 56"},  // setupStatusRowSite
{0xB8A59C, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 55 41 56 41 57 48 8B EC B8 70 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 49 63 D8"},  // setupStatusRow
{0xB8B2EC, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 48 8B 89 C8 03 00 00 48 85 C9"},  // refreshCostumeIcon
{0xC2A770, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 81 C8 00 00 00 48 85 C0 74 ?? 48 8B D1"},  // previewRecalculate
{0xC2BA80, "E8 ?? ?? ?? ?? 49 8B D4 48 8B CB E8 ?? ?? ?? ?? 41 B0 0C"},  // collectStatsWithFitMateriaSite
{0xC2BF8D, "E8 ?? ?? ?? ?? 8B 4C 24 30 39 48 08"},  // collectAbilitiesWithFitMateriaSite
{0xC2C040, "E8 ?? ?? ?? ?? 45 33 C0 44 38 44 24 23"},  // calculateCharacterStatsWithFitsSite
{0xC2C694, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C 8B C2 48 8B D9 48 8D 54 24 30 E8 ?? ?? ?? ?? 83 38 FF"},  // findAccessorySource
{0xC97D04, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 C7 02 00 00 00 00 48 8B DA 48 63 B9 B8 00 00 00"},  // collectNativeAbilities
{0xD92940, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 41 8A F0 48 8B DA 48 8B F9 E8 ?? ?? ?? ?? 48 85 C0"},  // findPreviewClass
{0xD94BDC, "40 53 B8 00 01 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 F0 00 00 00 48 8B 05 ?? ?? ?? ??"},  // removeMenuActor
{0xDAB118, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 ED 48 8B D9 39 69 08"},  // previewDestroyRequest
{0xDCBFA8, "40 53 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 39 51 48"},  // setSlateBrushResource
{0xDCC038, "48 89 5C 24 10 57 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00 C5 FC 10 99 40 03 00 00 C5 FC 10 91 60 03 00 00 C5 FC 10 4C 24 60 48 C7 44 24 40 00 00 00 00 48 8B F9 48 C7 44 24 50 00 00 00 00 C5 FC 10 44 24 40 C4 E1 F9 7E D8 C5 FC 11 81 40 03 00 00 C5 FC 11 89 60 03 00 00 C5 FC 11 5C 24 40 C5 FC 11 54 24 60 48 85 C0 0F 85 ?? ?? ?? ?? 48 8D 8F 30 03 00 00 48 8D 44 24 28 C5 F9 EF C0 C5 FA 7F 44 24 28 48 3B C8 74 ?? 48 C7 01 00 00 00 00 48 8D 54 24 30 48 83 C1 08 C5 F8 77 E8 ?? ?? ?? ?? 48 8B 5C 24 30 48 85 DB 74 ?? 83 6B 08 01 74 ?? C7 87 88 03 00 00 00 00 00 00"},  // refreshSlateBillboard
{0xDCC1BC, "48 89 5C 24 10 57 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 80 00 00 00 C5 FC 10 99 40 03 00 00 C5 FC 10 91 60 03 00 00 C5 FC 10 4C 24 60 48 C7 44 24 40 00 00 00 00 48 8B F9 48 C7 44 24 50 00 00 00 00 C5 FC 10 44 24 40 C4 E1 F9 7E D8 C5 FC 11 81 40 03 00 00 C5 FC 11 89 60 03 00 00 C5 FC 11 5C 24 40 C5 FC 11 54 24 60 48 85 C0 0F 85 ?? ?? ?? ?? 48 8D 8F 30 03 00 00 48 8D 44 24 28 C5 F9 EF C0 C5 FA 7F 44 24 28 48 3B C8 74 ?? 48 C7 01 00 00 00 00 48 8D 54 24 30 48 83 C1 08 C5 F8 77 E8 ?? ?? ?? ?? 48 8B 5C 24 30 48 85 DB 74 ?? 83 6B 08 01 74 ?? C7 87 80 03 00 00 00 00 00 00"},  // refreshWidgetBillboard
{0xDCE55D, "E8 ?? ?? ?? ?? 48 8B 8B E8 00 00 00 C5 F8 28 CE"},  // tickMenuPreviewSite
{0xDCF2F4, "40 53 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 74 24 30 48 8D 54 24 20"},  // equipmentSetWidgetOpacity
{0xDD5FED, "E8 ?? ?? ?? ?? 44 38 3D ?? ?? ?? ?? 0F 85 ?? ?? ?? ?? E8 ?? ?? ?? ??"},  // pumpGameMessagesSite
{0xDD8BB4, "33 C0 C6 01 01 48 89 41 08 48 89 41 10 88 41 20"},  // setInputHandled
{0xE8B948, "48 89 5C 24 08 48 89 74 24 10 57 B8 50 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B F9 48 8B F2 48 81 C1 28 01 00 00"},  // setEquipmentManualLabel
{0xE8E770, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 41 56 41 57 48 8B EC B8 50 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 10 02"},  // setPickerRowColor
{0xE91A0C, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 4C 8B F2 8B 49 34 85 C9 0F 85 ?? ?? ?? ?? 8B 7B 08 8D 47 01 89 43 08 3B 43 0C 7F ?? 48 8D 73 10 33 D2 48 8B CE E8 ?? ?? ?? ?? 4C 8B 43 20 8B C7 99 41 89 3E 4D 85 C0 B9 20 00 00 00 4C 0F 44 C6 48 8B 74 24 38 F7 F9 BA 01 00 00 00 48 63 C8 C4 E2 41 F7 C2 41 09 04 88 48 63 C7 48 8B 7C 24 40 48 C1 E0 06"},  // allocateArmorStat
{0xF581B4, "48 8B 81 C8 08 00 00 88 91 22 08 00 00"},  // equipmentSetScrollEnabled
{0xF97CCC, "48 89 5C 24 08 48 89 74 24 10 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 41 8B D8 48 8B F2 48 85 D2"},  // getWorldFromObject
{0xF99588, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 0F B6 D1 83 EA 01 74 ?? 83 FA 01"},  // getMenuWorld
{0xFE3AE8, "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 41 56 41 57 B8 60 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 83 B9 C8 08 00 00 00"},  // selectListItem
{0xFEC678, "48 8B C4 48 89 58 18 48 89 68 20 48 89 50 10 48 89 48 08 56 57 41 56 B8 50 00 00 00"},  // testAcquisitionFlag
{0xFFD394, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 44 0F B6 C1 E8 ?? ?? ?? ??"},  // getCostumeVariant
{0x109D94F, "E8 ?? ?? ?? ?? 33 FF 4C 8B F0 48 85 C0 0F 84 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 84 C0 74 ??"},  // spawnPartyActorSite
{0x10BB5D4, "48 8B 81 C8 08 00 00 89 91 3C 08 00 00"},  // equipmentSetVisibleRows
{0x1100BAC, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 FA 11 89 C0 08 00 00"},  // setPickerScrollOffset
{0x1106A6C, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 C7 44 24 30 00 00 00 00 48 8B 44 24 30"},  // setPickerLayer
{0x1107838, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 85 C9 74 ?? E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 84 C0 74 ??"},  // createWidgetInWorld
{0x110ABF0, "48 89 5C 24 08 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 80 B9 61 02 00 00 00"},  // playWidgetAnimation
{0x110E236, "E8 ?? ?? ?? ?? 80 7D 00 0C 8B CF"},  // tickFieldOutfitJobSite
{0x110E2D2, "E8 ?? ?? ?? ?? 48 81 C7 28 01 00 00 48 3B FD"},  // tickFieldOutfitJobSite2
{0x110E2F0, "48 89 5C 24 18 48 89 74 24 20 57 41 54 41 55 41 56 41 57 B8 70 02 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 B4 24 60 02 00 00 C5 F8 29 BC 24 50 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 40 02 00 00 65 48 8B 04 25 58 00 00 00"},  // tickFieldOutfitJob
{0x110EC1D, "E8 ?? ?? ?? ?? 0F B6 C8 88 4E 28"},  // classifyFieldOutfitChangeSite
{0x110EFEA, "E8 ?? ?? ?? ?? 38 46 08 0F 84 ?? ?? ?? ??"},  // fieldOutfitRebuildComparisonSite
{0x110F800, "48 89 6C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 B8 20 00 00 00"},  // classifyFieldOutfitChange
{0x11290C5, "E8 ?? ?? ?? ?? 41 B1 01 48 8B D0 45 8A C1 48 8B CF E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B F8"},  // identifyPickupArtworkSite
{0x11290D6, "E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 ?? 48 8B C8 E8 ?? ?? ?? ?? 84 C0 74 ?? 0F B6 55 50"},  // setPickupArtworkSite
{0x1168E54, "48 89 5C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 B8 60 0D 00 00"},  // tickMenuPreview
{0x117B058, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 C0 48 8B D9 48 89 41 08 88 41 18 48 89 44 24 30 48 89 41 10 48 8D 05 ?? ?? ?? ?? 48 89 01 E8 ?? ?? ?? ?? 48 8B C3 48 83 C4 20 5B C3 40 55 53 56 57 41 56 48 8B EC"},  // lookupShopCurrency
{0x11AAC70, "48 89 5C 24 18 48 89 7C 24 20 55 48 8B EC B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B DA"},  // loadMateriaRecord
{0x11AAFCC, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 D2 48 8D 05 ?? ?? ?? ?? 48 8B D9"},  // constructMateriaRecord
{0x11ACB54, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 C0 B8 40 01 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 30 48 8B 1D ?? ?? ?? ??"},  // previewCopy
{0x11AD9D8, "48 85 C9 74 ?? 48 89 5C 24 18 48 89 74 24 20"},  // accumulateMateriaStats
{0x11ADB70, "48 85 C9 74 ?? 48 89 5C 24 18 55 56"},  // accumulateMateriaSecondaryStats
{0x11ADE6C, "48 85 C9 74 ?? 55 53 56"},  // accumulateMateriaEffects
{0x11D7B44, "48 89 5C 24 20 55 56 57 48 8D 6C 24 B9 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 37 48 8B F1"},  // dispatchLinkedMateria
{0x12768D0, "40 55 53 56 41 54 41 55 41 56 41 57 48 8B EC"},  // previewBaseline
{0x1277FE8, "40 8A D7 E8 ?? ?? ?? ?? 40 8A D7", 3},  // applyBattleApWithFitsSite
{0x1278290, "48 89 5C 24 18 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8D AC 24 40 FF FF FF B8 C0 01 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ??"},  // applyBattleApWithFitsSite.target
{0x1278F64, "48 89 54 24 10 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C 8B C2"},  // registerAccessorySource
{0x1279210, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 44 8B 51 08 8D 68 E1 44 2B 51 34 4D 8B F9 4D 63 C8 4C 8B F2 48 8B F1 44 3B D5 74 ?? 41 8A 17 45 85 D2 74 ?? 48 8B 49 40 48 8D 46 38 48 63 5E 48 48 85 C9 48 0F 44 C8 48 2B DD 49 23 D9 8B 1C 99 83 FB FF 0F 85 ?? ?? ?? ?? 41 83 FA 04 0F 82 ?? ?? ?? ?? 41 8B CA D1 E9 83 C1 08 8B C1 FF C9 48 03 C0 48 03 C9 48 0B C5 48 0B CD 4C 0F BD C0 48 0F BD D1 B8 E0 FF FF FF 41 2B C0 C1 E8 06 1B C0 C4 E2 78 F2 C2 C4 E2 79 F7 CD 45 85 D2 7E ?? 83 7E 48 00 0F 84 ?? ?? ?? ?? 39 4E 48 0F 8C ?? ?? ?? ?? 8B 46 48 4C 8D 46 38 8B 5C 24 60 2B C5 41 23 C1 41 89 47 3C 48 8B 4E 40 48 63 D0 48 63 46 48"},  // insertArmorStat
{0x134FEEC, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 88 B8 78 01 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 60 44 8B A5 E0 00 00 00"},  // loadGameObject
{0x1351751, "E8 ?? ?? ?? ?? 49 8B 46 60 4C 8B C3"},  // loadWithShopOwnershipSite
{0x1351778, "E8 ?? ?? ?? ?? 49 8B CE E8 ?? ?? ?? ?? 4C 8B C3 41 80 38 06"},  // saveWithShopOwnershipSite
{0x1351BD0, "48 89 5C 24 08 57 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 E8 ?? ?? ?? ?? 84 C0 74 ?? 0F B6 4B 68"},  // writeSave
{0x1352044, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 41 54 41 55 41 56 41 57 48 8B EC B8 60 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 45 33 ED 48 8B F1"},  // readSave
{0x139335C, "40 53 B8 60 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 E8 ?? ?? ?? ?? 48 C7 03 00 00 00 00"},  // collectBattleStartEffects
{0x13C4790, "B8 88 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 33 C9 48 85 C0 0F 84 ?? ?? ?? ?? 48 81 C4 88 00 00 00 C3 CC B8 38 00 00 00 E8 ?? ?? ?? ??"},  // getCanvasSlotClass
{0x141918C, "40 53 56 57 B8 70 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 74 24 60 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 50 48 8B B4 24 B0 00 00 00"},  // spawnPartyActor
{0x15337B0, "48 89 5C 24 08 48 89 74 24 10 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 49 8B D8 40 8A FA 48 8B F1 E8 ?? ?? ?? ?? 33 D2"},  // showPickupNotice
{0x1533820, "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 56 B8 70 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 80 3D ?? ?? ?? ?? 00"},  // showRankUpNotice
{0x158920C, "48 89 5C 24 10 55 48 8B EC B8 60 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 74 24 50"},  // setWidgetPivot
{0x16B6DD8, "B8 68 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 45 33 C9"},  // flushOutfitPackageLoads
{0x178F058, "48 85 C9 0F 84 ?? ?? ?? ?? 55 53 56 57 41 56"},  // previewExportStats
{0x17907C8, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8D 05 ?? ?? ?? ?? 48 89 01 48 83 C1 08 48 83 C4 28 E9 ?? ?? ?? ?? 40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 48 83 C1 08 E8 ?? ?? ?? ??"},  // previewDestroy
{0x17907EC, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 48 83 C1 08 E8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 03 48 8B C3 48 83 C4 20"},  // previewConstruct
{0x17F1369, "E8 ?? ?? ?? ?? 48 8B 8B 50 05 00 00 48 85 C9 74 ?? E8 ?? ?? ?? ??"},  // equipmentRefreshCategoriesSite
{0x17F1974, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 58 FC FF FF"},  // equipmentKeyDown
{0x17F1AC7, "E8 ?? ?? ?? ?? EB ?? 3C 12"},  // backOutfitListSite
{0x17F4C1D, "E8 ?? ?? ?? ?? 4C 8B 85 70 01 00 00 4C 8B CF"},  // switchOutfitMemberSite
{0x17F4E80, "E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 80 FA 0C 75 ??"},  // switchOutfitMemberSite2
{0x181B644, "48 85 D2 74 ?? 48 89 5C 24 08 48 89 74 24 18 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C 8B C2"},  // removeAccessoryEffects
{0x1853DA0, "E8 ?? ?? ?? ?? 48 8B 5C 24 50 48 8B 74 24 60 48 8B 7C 24 68 48 83 C4 30 41 5F 41 5E 5D C3 48 8B 53 18 4C 8D 45 28 E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 0F B6 02 4C 8D 0D ?? ?? ?? ?? 48 FF C2 48 89 53 20 4D 8B 0C C1 48 8D 05 ?? ?? ?? ?? 4C 3B C8 74 ?? 48 8B 4B 18 4C 8D 45 F0 48 8B D3 41 FF D1 EB ?? 45 8B 4A 38 4C 8B C2 48 8D 55 F0 49 8B CA 41 FF 93 B8 00 00 00 E9 ?? ?? ?? ?? 8A 0A 48 8D 42 01 48 89 43 20 88 4D F0 E9 ?? ?? ?? ?? 48 8B 43 78 EB ?? 48 8B 40 10 4C 39 10 75 ?? 48 8B 40 08 48 89 43 38 E9 ?? ?? ?? ?? 4C 8B C2 49 8B CA 48 8D 55 F0 FF D0 E9 ?? ?? ?? ?? CC CC 48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9"},  // equipmentSetupCategorySite
{0x1853E5C, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 B4 24 80 00 00 00"},  // equipmentSetupCategory
{0x18BCA8C, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 8A D1 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 ?? E8 ?? ?? ?? ?? 48 83 C4 28 C3 CC CC CC 48 8B C4 48 89 58 08 48 89 70 10"},  // requestFieldUpdate
{0x190DE23, "E8 ?? ?? ?? ?? 48 8B 5C 24 40 48 8B 74 24 48 48 83 C4 30 5F C3 4C 8B 93 80 00 00 00 49 8B 42 20 48 89 83 80 00 00 00 41 8B 42 40 48 0F BA E0 08 72 ?? 49 63 52 4C 48 8D 0D ?? ?? ?? ?? 48 03 53 28 48 89 53 38 4D 8B 1A 49 8B 83 D0 00 00 00 48 3B C1 75 ?? 48 8D 44 24 20 48 3B C2 74 ?? 41 8B 42 40 48 0F BA E0 1E 73 ?? 41 8B 42 3C 48 8D 4C 24 20 41 0F AF 42 38 4C 63 C0 E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 48 8B 4B 18 4C 8D 44 24 20 48 8B D3 41 FF D1 E9 ?? ?? ?? ?? 48 8B 43 78 E9 ?? ?? ?? ?? 45 8B 4A 38 4C 8B C2 48 8D 54 24 20 49 8B CA 41 FF 93 B8 00 00 00 E9 ?? ?? ?? ?? 4C 8B C2 49 8B CA 48 8D 54 24 20 FF D0 E9 ?? ?? ?? ?? CC CC CC 48 89 5C 24 10"},  // equipmentSelectCategorySite
{0x190DEF4, "48 89 5C 24 10 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 0F B6 81 90 05 00 00"},  // equipmentSelectCategory
{0x19581F0, "48 85 D2 74 ?? 48 63 42 38 4C 8D 42 30 3B 41 38"},  // isObjectOfClass
{0x1987330, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 ?? 48 8B 01 48 83 C4 28 48 FF A0 68 01 00 00"},  // getFieldWorld
{0x1CC0700, "3E 40 55 53 56 57 41 54 41 55 41 56 41 57 48 81 EC F8 00 00 00"},  // oodleDecompress
{0x2215BD4, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 4C 8B C9 48 8B 88 F0 04 00 00 48 85 C9 74 ?? 44 8B C2 49 8B D1 E8 ?? ?? ?? ?? 48 83 C4 28 C3 CC 48 89 5C 24 10 57 B8 40 00 00 00"},  // addInventoryCurrency
{0x27B50DC, "48 89 5C 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 10 02"},  // setSlateBrushTint
{0x284AB74, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 60 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 44 3B 05 ?? ?? ?? ?? 41 8B F1 49 8B D8 48 8B EA 48 8B F9 75 ??"},  // createWidgetObject
{0x3164870, "48 8B 89 98 02 00 00 E8 ?? ?? ?? ?? 48 8B 5C 24 50", 7},  // commitChestWithOutfitNotificationSite
{0x326C415, "E8 ?? ?? ?? ?? 48 83 C4 28 C3 CC 40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 65 48 8B 04 25 58 00 00 00 48 8B D9 B9 68 02 00 00 48 8B 00 8B 04 01 39 05 ?? ?? ?? ?? 7E ?? 48 8D 0D ?? ?? ?? ??"},  // updateFieldAfterChangingRoomSite
{0x3444D20, "48 89 5C 24 08 48 89 6C 24 18 48 89 54 24 10 56 57 41 56 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B B1 70 01 00 00"},  // commitChest
{0x3583CFC, "48 89 5C 24 08 48 89 54 24 10 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 45 8A C8"},  // getEquippedCostumeSpec
{0x35852DC, "48 89 5C 24 08 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 FF 48 8B DA 48 85 D2"},  // findCostumeVariant
{0x35855D0, "48 89 4C 24 08 B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 30"},  // testChangingRoomOutfit
{0x358E4F0, "48 89 5C 24 10 55 56 57 41 56 41 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 63 F2"},  // pressChangingRoomOutfit
{0x358E55D, "E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ??"},  // canPressChangingRoomOutfitSite
{0x358E7F3, "E8 ?? ?? ?? ?? 33 D2 48 8B CF E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8B CF"},  // commitChangingRoomVariantSite
{0x358E88C, "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 54 41 55 41 56 41 57 48 8D 68 A1 B8 A0 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C 63 FA"},  // highlightChangingRoomRow
{0x358ED0C, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8B EC B8 70 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B F1 4D 63 E0"},  // setupChangingRoomRow
{0x358F060, "48 89 5C 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 83 B9 18 04 00 00 02"},  // buildChangingRoom
{0x358F351, "E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 0F 84 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ??"},  // appendChangingRoomOutfitsSite
{0x358F4EE, "E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? C5 FA 10 05 ?? ?? ?? ?? 48 8B 15 ?? ?? ?? ?? 41 B9 01 00 00 00 C5 FA 11 44 24 28 C5 E8 57 D2 48 8B CE"},  // focusChangingRoomOutfitSite
{0x35950FC, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 65 48 8B 04 25 58 00 00 00 48 8D 35 ?? ?? ?? ??"},  // queueChangingRoomRefresh
{0x35A7798, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 48 8B EC B8 70 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 0F B6 81 90 05 00 00"},  // equipmentPressCategory
{0x35A7CA4, "48 89 5C 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 B0 FE FF FF B8 50 02 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9"},  // equipmentPressPicker
{0x35A8230, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 B8 60 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 8A 81 90 05 00 00"},  // equipmentSelectPicker
{0x35A8484, "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 30 DA FF FF"},  // equipmentSetupPicker
{0x35A8CD0, "40 53 B8 90 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 FA 10 05 ?? ?? ?? ?? C6 81 90 05 00 00 24"},  // closeEquipmentPicker
{0x35D7B4B, "E8 ?? ?? ?? ?? 4C 8D 45 B7 48 8D 55 D7 48 8D 4D C7 E8 ?? ?? ?? ?? 48 8B D0 48 8D 4D C7 E8 ?? ?? ?? ?? 48 8D 4D D7 E8 ?? ?? ?? ?? 44 8B 43 34"},  // buildMainMenuSpellsWithFitsSite
{0x35EDDD2, "E8 ?? ?? ?? ?? F6 C3 02 74 ?? 48 8B 4D A0"},  // setEquipmentManualTextSite
{0x369E95D, "E8 ?? ?? ?? ?? EB ?? 48 8B CF E8 ?? ?? ?? ?? EB ?? 83 EA 06"},  // openNewGameOptionsSite
{0x36A089C, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 30 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 ED 48 8B F1 39 A9 00 04 00 00"},  // openNewGameOptions
{0x36B8138, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 41 83 C0 0A"},  // setupExpandedStatusRow
{0x370C7E0, "40 53 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B D9 E8 ?? ?? ?? ?? 48 8B D3 48 8B 88 78 01 00 00"},  // getCurrentShop
{0x371648C, "48 89 5C 24 08 48 89 74 24 10 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B F2 48 8B D9 E8 ?? ?? ?? ?? 48 8B B8 48 02 00 00"},  // showOutfitMessage
{0x37233BC, "B8 38 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 89 58 01 00 00"},  // showOptionDialog
{0x377D52A, "E8 ?? ?? ?? ?? 41 F6 DC 48 8D 8F 60 07 00 00"},  // renderShopProductDetailsSite
{0x377E4A7, "E8 ?? ?? ?? ?? EB ?? 4C 89 75 97"},  // formatShopBuyConfirmationSite
{0x37867D4, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B EA 49 8B F8 48 8D 54 24 30 48 8B F1 E8 ?? ?? ?? ?? 48 8B 5C 24 38 48 85 DB 74 ?? 48 8B 07 48 8D 4B 08 48 8B 57 08 4C 8B 00 4C 89 03 E8 ?? ?? ?? ?? C7 43 78 FF FF FF FF 48 8B 03 4C 8B CB 44 0F B7 C0 8B D0 C1 EA 10 48 C1 E8 20 41 8D 0C D0 C1 E1 10 41 03 C8 41 C1 E8 04"},  // appendShopProductNames
{0x3787738, "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E9 B8 B8 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 FF 45 33 F6"},  // setShopPurchaseQuantity
{0x378830C, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 85 D2 78 ?? 3B 51 70"},  // shopCheckAffordability
{0x3788758, "48 89 5C 24 18 48 89 74 24 20 55 57 41 55 41 56 41 57 48 8D 6C 24 E0 B8 20 01 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 10"},  // checkShopProductStock
{0x378A3D4, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 B8 D0 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 63 FA"},  // commitShopPurchase
{0x378A7C4, "48 89 5C 24 08 57 B8 20 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 63 FA 48 8B D9 8B D7 E8 ?? ?? ?? ?? 45 33 DB"},  // getShopProduct
{0x3790F74, "48 89 5C 24 20 48 89 54 24 10 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 70 FF FF FF"},  // buildShopProducts
{0x3791495, "E8 ?? ?? ?? ?? 49 8D 9E 98 00 00 00"},  // appendFitsToShopProductsSite
{0x3791592, "E8 ?? ?? ?? ?? 49 8D 4E 14 E8 ?? ?? ?? ??"},  // sortShopProductsForDisplaySite
{0x37933B5, "E8 ?? ?? ?? ?? 41 8B D6 48 8B CF E8 ?? ?? ?? ?? 41 8B D6"},  // shopCanAffordProductSite
{0x37934FA, "E8 ?? ?? ?? ?? 0F B6 D0 48 8B CE E8 ?? ?? ?? ?? 44 89 7D AF"},  // shopProductIconSite
{0x379397F, "E8 ?? ?? ?? ?? 8B D6 48 8B CB E8 ?? ?? ?? ?? 8B D6 48 8B CB"},  // shopCanAffordProductSite2
{0x3793B77, "E8 ?? ?? ?? ?? 48 8B D3 44 0F B6 E8 48 8D 4D 97"},  // shopProductIconSite2
{0x3793F84, "48 89 5C 24 08 48 89 74 24 18 48 89 54 24 10 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 41 8A 00"},  // getShopProductIcon
{0x3795E3C, "48 89 5C 24 10 44 88 4C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 D9 B8 C0 00 00 00"},  // showShopProductDetails
{0x379674C, "E8 ?? ?? ?? ?? 84 C0 EB ?? 44 39 63 3C"},  // shopCanAffordProductSite3
{0x3796D83, "E8 ?? ?? ?? ?? EB ?? 48 8D 4F 18 E8 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ??"},  // buildShopProductsSite
{0x3A8DA90, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 39 91 20 13 00 00"},  // setMaterialPackFallback
{0x3D5C7A8, "B8 38 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 44 8B C1"},  // addGil
{0x3D64144, "48 89 5C 24 08 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 0F B6 F9 8B DA 40 80 FF 0E"},  // setCostumeVariant
{0x3D9A3B8, "48 89 5C 24 10 48 89 74 24 18 48 89 7C 24 20 55 41 54 41 55 41 56 41 57 48 8B EC B8 70 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B DA 4C 8B F9"},  // buildMainMenuSpells
{0x3D9D390, "48 8B C4 48 89 58 08 48 89 70 20 48 89 50 10 55 57 41 56"},  // commitQuest
{0x3DA1245, "E8 ?? ?? ?? ?? 48 8B 1E 48 85 DB 75 ?? 45 85 FF"},  // commitQuestWithOutfitNotificationSite
{0x3DB1090, "48 8B C4 48 89 58 10 48 89 70 18 48 89 48 08 55 57 41 54 41 56 41 57 48 8D 68 B1 B8 B0 00 00 00"},  // formatShopBuyConfirmation
{0x449E4E1, "48 8B 01 FF 50 48 49 8D 8D A8 00 00 00"},  // nativeOutfitMountSite
{0x464655C, "40 53 B8 80 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 78 48 8B 91 A0 03 00 00"},  // getSlateScrollEnd
{0x4659D54, "B8 28 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 80 A1 DC 04 00 00 DF"},  // setSlateScrollOffset
{0x4ABE218, "48 89 5C 24 08 55 56 57 41 56 41 57 B8 40 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 33 FF"},  // addCanvasChild
{0x4BACD78, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 F0 FE FF FF B8 10 02 00 00 E8 ?? ?? ?? ?? 48 2B E0 C5 F8 29 B4 24 00 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 F8 00 00 00 44 8A B5 70 01 00 00"},  // mountLooseStockOutfitSite.target
{0x4BADAC9, "E8 ?? ?? ?? ?? 41 8D 4C 24 01 84 C0"},  // mountLooseStockOutfitSite
