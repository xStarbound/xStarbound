#include "StarModsMenu.hpp"
#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarCanvasWidget.hpp"
#include "StarGuiContext.hpp"
#include "StarGuiReader.hpp"
#include "StarImageWidget.hpp"
#include "StarLabelWidget.hpp"
#include "StarListWidget.hpp"
#include "StarLocalization.hpp"
#include "StarLogging.hpp"
#include "StarPaneManager.hpp"
#include "StarRoot.hpp"
#include "StarScrollArea.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTextBoxWidget.hpp"

#include <algorithm>

namespace Star {

namespace {

  bool isUnknownAuthor(String const& author) {
    String trimmed = author.trim();
    return trimmed.empty() || trimmed == "<n/a>";
  }

} // namespace

ModsMenu::ModsMenu(PaneManager* paneManager, ModProfileManagerPtr profileManager, SaveSwapCallback onSaveSwap)
    : m_paneManager(paneManager),
      m_profileManager(std::move(profileManager)),
      m_onSaveSwap(std::move(onSaveSwap)) {
  auto assets = Root::singleton().assets();

  GuiReader reader;
  reader.registerCallback("linkbutton", bind(&ModsMenu::openLink, this));
  reader.registerCallback("workshopbutton", bind(&ModsMenu::openWorkshop, this));
  reader.registerCallback("toggleEnabled", bind(&ModsMenu::toggleSelectedEnabled, this));
  reader.registerCallback("toggleLocalOnly", bind(&ModsMenu::toggleSelectedLocalOnly, this));
  reader.registerCallback("toggleAllNonLocal", [this](Widget*) { toggleAllNonLocal(); });
  reader.registerCallback("toggleAllMods", [this](Widget*) { toggleAllMods(); });
  reader.registerCallback("applybutton", [this](Widget*) { applyChanges(false); });
  reader.registerCallback("applytosavebutton", [this](Widget*) { applyChanges(true); });
  reader.registerCallback("searchChanged", [this](Widget*) { onSearchChanged(); });
  reader.registerCallback("cycleSort", [this](Widget*) { cycleSortMode(); });
  reader.construct(assets->json("/interface/modsmenu/modsmenu.config:paneLayout"), this);

  m_modList = fetchChild<ListWidget>("mods.list");
  if (auto w = findChild<CanvasWidget>("searchBarCanvas")) m_searchBarCanvas = w;
  if (auto w = findChild<TextBoxWidget>("searchInput")) m_searchInput = w;
  if (auto w = findChild<ButtonWidget>("sortButton")) m_sortButton = w;
  if (auto w = findChild<LabelWidget>("modname")) m_modName = w;
  if (auto w = findChild<LabelWidget>("modauthor")) m_modAuthor = w;
  if (auto w = findChild<LabelWidget>("modversion")) m_modVersion = w;
  if (auto w = findChild<LabelWidget>("modpath")) m_modPath = w;
  if (auto w = findChild<LabelWidget>("moddescription")) m_modDescription = w;
  if (auto w = findChild<LabelWidget>("statuslabel")) m_statusLabel = w;

  m_linkButton = fetchChild<ButtonWidget>("linkbutton");
  m_copyLinkButton = fetchChild<ButtonWidget>("copylinkbutton");
  if (auto w = findChild<ButtonWidget>("enabledCheckbox")) m_enabledCheckbox = w;
  if (auto w = findChild<ButtonWidget>("localOnlyCheckbox")) m_localOnlyCheckbox = w;
  if (auto w = findChild<ButtonWidget>("toggleNonLocalButton")) m_toggleNonLocalButton = w;
  if (auto w = findChild<ButtonWidget>("toggleAllModsButton")) m_toggleAllModsButton = w;
  if (auto w = findChild<ButtonWidget>("applybutton")) m_applyButton = w;
  if (auto w = findChild<ButtonWidget>("applyToSaveButton")) m_applyToSaveButton = w;
  m_workshopButton = fetchChild<ButtonWidget>("workshopbutton");

  auto linkLabel = fetchChild<LabelWidget>("linklabel");
  auto copyLinkLabel = fetchChild<LabelWidget>("copylinklabel");

  auto& guiContext = GuiContext::singleton();
  bool hasDesktopService = (bool)guiContext.applicationController()->desktopService();

  // Workshop button is enabled whenever any DesktopService (Steam overlay or SDL_OpenURL) is available.
  m_workshopButton->setEnabled(hasDesktopService);

  m_linkButton->setVisibility(hasDesktopService);
  m_copyLinkButton->setVisibility(!hasDesktopService);
  m_linkButton->setEnabled(false);
  m_copyLinkButton->setEnabled(false);

  linkLabel->setVisibility(hasDesktopService);
  copyLinkLabel->setVisibility(!hasDesktopService);

  /* FezzedOne: Always have the 'Apply' and 'Apply to Save' buttons enabled. */
  // bool loadedOnlyBase = assets && assets->settings().loadedOnlyBase;
  if (m_applyButton) {
    m_applyButton->setText(Localization::getString(assets, "modsMenu.applyButton", "Apply"));
    m_applyButton->setEnabled(true /* loadedOnlyBase */);
  }
  if (m_applyToSaveButton) {
    m_applyToSaveButton->setText(Localization::getString(assets, "modsMenu.applyToSaveButton", "Apply to Save"));
    m_applyToSaveButton->setVisibility((bool)m_profileManager);
    m_applyToSaveButton->setEnabled(/* loadedOnlyBase && */ (bool)m_profileManager);
  }
  if (auto lbl = findChild<LabelWidget>("enabledLabel"))
    lbl->setText(Localization::getString(assets, "modsMenu.enabledLabel", "Enabled"));
  if (auto lbl = findChild<LabelWidget>("localOnlyLabel"))
    lbl->setText(Localization::getString(assets, "modsMenu.localOnlyLabel", "Local Only"));

  if (m_sortButton)
    m_sortButton->setText(sortModeCaption(m_sortMode));

  if (m_searchInput) {
    m_searchInput->setHint(Localization::getString(assets, "modsMenu.searchHint", "Search mods..."));
    m_searchInput->setOnEscapeKeyCallback([this](Widget*) {
      if (!m_searchInput->getText().empty())
        m_searchInput->setText("", true);
      m_searchInput->blur();
    });
  }

  layoutDynamicControls();
  refreshModList();
}

void ModsMenu::layoutDynamicControls() {
  // 1. Place Search Bar + Sort Button cleanly across the top of the mod list
  //    (flush with mod cards and clear of the vertical scrollbar lane),
  //    and align the footer Apply button + Save label below the list.
  if (auto modsScroll = findChild<ScrollArea>("mods")) {
    auto modsRect = modsScroll->relativeBoundRect();

    constexpr int SearchBarStripHeight = 21;
    if ((m_searchInput || m_sortButton) && modsRect.height() > SearchBarStripHeight + 36) {
      int barLeft = modsRect.xMin() + 1;
      // Align right edge flush with the mod cards, stopping clear of the vertical scrollbar track.
      int barRight = modsRect.xMin() + modsScroll->areaSize()[0] - 1;
      modsScroll->setSize({modsRect.width(), modsRect.height() - SearchBarStripHeight});

      int barY = modsRect.yMax() - SearchBarStripHeight + 3;
      int sortW = m_sortButton ? m_sortButton->size()[0] : 62;
      int sortX = std::max(barLeft + 44, barRight - sortW);
      int searchBoxW = std::max(40, sortX - barLeft - 3);

      if (m_sortButton)
        m_sortButton->setPosition({sortX, barY});

      if (m_searchBarCanvas) {
        m_searchBarCanvas->setPosition({barLeft, barY});
        m_searchBarCanvas->setSize({searchBoxW, 16});
        m_searchBarCanvas->clear();
        m_searchBarCanvas->drawRect(RectF(0, 0, (float)searchBoxW, 16.0f), Vec4B(72, 76, 84, 255));
        m_searchBarCanvas->drawRect(RectF(1, 1, (float)(searchBoxW - 1), 15.0f), Vec4B(11, 12, 15, 255));
        m_searchBarCanvas->drawRect(RectF(1, 14, (float)(searchBoxW - 1), 15.0f), Vec4B(6, 6, 8, 255));
      }

      if (m_searchInput) {
        m_searchInput->setPosition({barLeft + 5, barY + 3});
        m_searchInput->setMaxWidth(std::max(30, searchBoxW - 12));
      }
    }

    int listBottom = modsRect.yMin();
    int workshopY = m_workshopButton ? m_workshopButton->position()[1] : 16;
    if (m_applyButton) {
      int btnH = m_applyButton->size()[1];
      int btnW = m_applyButton->size()[0];
      int curY = m_applyButton->position()[1];
      int targetY = curY;
      if (curY + btnH > listBottom - 4)
        targetY = std::max(8, std::min(workshopY, listBottom - btnH - 5));
      m_applyButton->setPosition({m_applyButton->position()[0], targetY});
      int nextX = m_applyButton->position()[0] + btnW + 4;
      if (m_applyToSaveButton && m_profileManager) {
        m_applyToSaveButton->setPosition({nextX, targetY});
        nextX += m_applyToSaveButton->size()[0] + 4;
      }
      if (m_statusLabel)
        m_statusLabel->setPosition({nextX + 4, targetY + (btnH - 7) / 2});
    } else if (m_statusLabel) {
      int targetY = std::max(10, std::min(workshopY + 4, listBottom - 12));
      m_statusLabel->setPosition({10, targetY});
    }
  }

  // 2. Reserve space along the bottom of descriptionscrollarea for per-mod checkboxes
  //    (Enabled, Local Only) and bulk toggle buttons (Non-Local, All Mods).
  //    On wide layouts all 4 fit on a single sleek bottom bar; on narrower vanilla layouts
  //    they automatically stack into 2 compact rows without clipping.
  if (auto descScroll = findChild<ScrollArea>("descriptionscrollarea")) {
    auto descRect = descScroll->relativeBoundRect();
    bool hasBulkButtons = (bool)m_toggleNonLocalButton || (bool)m_toggleAllModsButton;
    int nonLocalW = m_toggleNonLocalButton ? m_toggleNonLocalButton->size()[0] : 86;
    int allModsW = m_toggleAllModsButton ? m_toggleAllModsButton->size()[0] : 78;
    int bulkGroupW = nonLocalW + allModsW + 4;
    bool singleRow = !hasBulkButtons || (descRect.width() >= 152 + bulkGroupW + 8);
    int stripHeight = singleRow ? 20 : 38;

    if (descRect.height() > stripHeight + 24) {
      descScroll->setPosition({descRect.xMin(), descRect.yMin() + stripHeight});
      descScroll->setSize({descRect.width(), descRect.height() - stripHeight});
    }

    int cbX = descRect.xMin() + 4;
    int cbY = singleRow ? (descRect.yMin() + 4) : (descRect.yMin() + 22);
    if (m_enabledCheckbox)
      m_enabledCheckbox->setPosition({cbX, cbY});
    if (auto lbl = findChild<Widget>("enabledLabel"))
      lbl->setPosition({cbX + 14, cbY + 1});
    if (m_localOnlyCheckbox)
      m_localOnlyCheckbox->setPosition({cbX + 74, cbY});
    if (auto lbl = findChild<Widget>("localOnlyLabel"))
      lbl->setPosition({cbX + 88, cbY + 1});

    if (hasBulkButtons) {
      int btnY = descRect.yMin() + 2;
      int rightEdge = descRect.xMax() - 2;
      int allX = singleRow ? (rightEdge - allModsW) : (cbX + nonLocalW + 4);
      int nonLocalX = singleRow ? (allX - nonLocalW - 4) : cbX;
      if (m_toggleNonLocalButton)
        m_toggleNonLocalButton->setPosition({nonLocalX, btnY});
      if (m_toggleAllModsButton)
        m_toggleAllModsButton->setPosition({allX, btnY});
    }
  }
}

void ModsMenu::show() {
  Pane::show();
  refreshModList();
  if (auto assets = Root::singleton().assets(); assets && assets->filesystemDirty())
    notifyFilesystemDirty();
}

void ModsMenu::notifyFilesystemDirty() {
  if (m_applyButton)
    m_applyButton->setEnabled(true);
  if (m_applyToSaveButton && m_profileManager)
    m_applyToSaveButton->setEnabled(true);
  setStatus(Localization::getString(
      Root::singleton().assets(),
      "modsMenu.modsChangedOnDisk",
      "^yellow;Mods changed on disk - Apply or Apply to Save"));
}

void ModsMenu::refreshModList() {
  auto& root = Root::singleton();
  auto assets = root.assets();
  bool loadedOnlyBase = assets && assets->settings().loadedOnlyBase;

  Maybe<String> previousSelectedPath;
  if (auto idx = selectedModIndex())
    previousSelectedPath = m_mods[*idx].sourcePath;

  m_pendingDisabledPaths = root.disabledAssetSources();
  m_hasPendingChanges = false;
  if (m_applyButton)
    m_applyButton->setEnabled(true /* loadedOnlyBase */);
  if (m_applyToSaveButton)
    m_applyToSaveButton->setEnabled(/* loadedOnlyBase && */ (bool)m_profileManager);

  if (m_profileManager) {
    m_mods = m_profileManager->discoverMods(
        root.configuredAssetDirectories(), root.modDirectories(), m_pendingDisabledPaths);
  } else {
    m_mods.clear();
    for (auto const& sourcePath : assets->assetSources()) {
      auto metadata = assets->assetSourceMetadata(sourcePath);
      ModEntry mod;
      mod.sourcePath = sourcePath;
      mod.friendlyName = bestModName(metadata, sourcePath);
      mod.name = metadata.value("name", "").isType(Json::Type::String) ? metadata.value("name", "").toString() : "";
      mod.author = metadata.value("author", "<n/a>").isType(Json::Type::String) ? metadata.value("author", "<n/a>").toString() : "<n/a>";
      auto ver = metadata.value("version", "<n/a>");
      mod.version = ver.isType(Json::Type::String) ? ver.toString() : ((ver.isType(Json::Type::Int) || ver.isType(Json::Type::Float)) ? ver.repr() : "<n/a>");
      mod.description = metadata.value("description", "<n/a>").isType(Json::Type::String) ? metadata.value("description", "<n/a>").toString() : "<n/a>";
      mod.link = metadata.value("link", "").isType(Json::Type::String) ? metadata.value("link", "").toString() : "";
      mod.workshopId = SteamWorkshopClient::detectWorkshopId(sourcePath, metadata);
      if (mod.link.empty() && mod.workshopId)
        mod.link = SteamWorkshopClient::workshopItemUrl(*mod.workshopId);
      mod.id = ModProfileManager::canonicalModId(sourcePath, metadata, mod.workshopId);
      mod.isCore = (mod.name == "base" || mod.name == "xSBassets");
      mod.enabled = true;
      if (auto icon = metadata.ptr("icon"); icon && icon->isType(Json::Type::String))
        mod.icon = icon->toString();
      m_mods.append(std::move(mod));
    }
  }

  rebuildVisibleList(previousSelectedPath);
  updateBulkToggleButtons();

  if (loadedOnlyBase) {
    setStatus(Localization::getString(
        assets, "modsMenu.modsNotLoadedStatus", "^orange;Mods not loaded - Apply or Apply to Save"));
  } else if (m_profileManager) {
    auto activeNonLocal = ModProfileManager::extractActiveNonLocalModIds(m_mods);
    auto dirs = m_profileManager->resolveActiveSaveDirectories(activeNonLocal);
    String slotText = dirs.usesLegacyRoot
                          ? Localization::getString(assets, "modsMenu.defaultSaveName", "default")
                          : dirs.combinationKey;
    if (auto activeProfile = m_profileManager->profileById(m_profileManager->activeProfileId())) {
      setStatus(Localization::format(
          assets,
          "modsMenu.saveStatusNamed",
          "Save: <name> (<slot>)",
          {{"name", activeProfile->name}, {"slot", slotText}}));
    } else {
      setStatus(Localization::format(
          assets, "modsMenu.saveStatusSlot", "Save: <slot>", {{"slot", slotText}}));
    }
  }
}

void ModsMenu::rebuildVisibleList(Maybe<String> const& preserveSourcePath) {
  auto assets = Root::singleton().assets();
  String query = m_searchQuery.trim().toLower();

  m_visibleIndices.clear();
  m_visibleIndices.reserve(m_mods.size());
  for (size_t i = 0; i < m_mods.size(); ++i) {
    auto const& mod = m_mods[i];
    if (!query.empty()) {
      bool matches = mod.friendlyName.toLower().contains(query) || mod.name.toLower().contains(query) || mod.author.toLower().contains(query) || mod.sourcePath.toLower().contains(query) || (mod.workshopId && mod.workshopId->contains(query));
      if (!matches)
        continue;
    }
    m_visibleIndices.append(i);
  }

  if (m_sortMode == SortMode::Name) {
    std::stable_sort(m_visibleIndices.begin(), m_visibleIndices.end(), [this](size_t a, size_t b) {
      String na = m_mods[a].friendlyName.toLower();
      String nb = m_mods[b].friendlyName.toLower();
      if (na != nb)
        return na < nb;
      return a < b;
    });
  } else if (m_sortMode == SortMode::Author) {
    std::stable_sort(m_visibleIndices.begin(), m_visibleIndices.end(), [this](size_t a, size_t b) {
      bool unkA = isUnknownAuthor(m_mods[a].author);
      bool unkB = isUnknownAuthor(m_mods[b].author);
      if (unkA != unkB)
        return !unkA; // Real authors before unknown/<n/a>
      String aa = m_mods[a].author.toLower();
      String ab = m_mods[b].author.toLower();
      if (aa != ab)
        return aa < ab;
      String na = m_mods[a].friendlyName.toLower();
      String nb = m_mods[b].friendlyName.toLower();
      if (na != nb)
        return na < nb;
      return a < b;
    });
  }

  m_modList->clear();
  size_t restoredRow = NPos;
  for (size_t row = 0; row < m_visibleIndices.size(); ++row) {
    auto const& mod = m_mods[m_visibleIndices[row]];
    auto newItem = m_modList->addItem();
    newItem->fetchChild<LabelWidget>("name")->setText(formatModRowLabel(mod));
    if (!mod.icon.empty() && assets->assetExists(AssetPath::split(mod.icon).basePath)) {
      if (auto modIcon = newItem->findChild<ImageWidget>("icon"))
        modIcon->setImage(mod.icon);
    }
    if (preserveSourcePath && mod.sourcePath == *preserveSourcePath)
      restoredRow = row;
  }

  m_lastSelectedIndex = NPos;
  if (restoredRow != NPos)
    m_modList->setSelected(restoredRow);
  updateSelectionUi();
}

void ModsMenu::onSearchChanged() {
  if (!m_searchInput)
    return;
  String nextQuery = m_searchInput->getText();
  if (nextQuery == m_searchQuery)
    return;

  Maybe<String> selectedPath;
  if (auto idx = selectedModIndex())
    selectedPath = m_mods[*idx].sourcePath;

  m_searchQuery = std::move(nextQuery);
  rebuildVisibleList(selectedPath);
}

void ModsMenu::cycleSortMode() {
  Maybe<String> selectedPath;
  if (auto idx = selectedModIndex())
    selectedPath = m_mods[*idx].sourcePath;

  switch (m_sortMode) {
    case SortMode::Default:
      m_sortMode = SortMode::Name;
      break;
    case SortMode::Name:
      m_sortMode = SortMode::Author;
      break;
    case SortMode::Author:
      m_sortMode = SortMode::Default;
      break;
  }

  if (m_sortButton)
    m_sortButton->setText(sortModeCaption(m_sortMode));

  rebuildVisibleList(selectedPath);
}

String ModsMenu::sortModeCaption(SortMode mode) {
  auto assets = Root::singleton().assets();
  switch (mode) {
    case SortMode::Default:
      return Localization::getString(assets, "modsMenu.sortDefault", "Default");
    case SortMode::Name:
      return Localization::getString(assets, "modsMenu.sortName", "Name A-Z");
    case SortMode::Author:
      return Localization::getString(assets, "modsMenu.sortAuthor", "Author");
  }
  return Localization::getString(assets, "modsMenu.sortDefault", "Default");
}

Maybe<size_t> ModsMenu::selectedModIndex() const {
  size_t selectedRow = m_modList->selectedItem();
  if (selectedRow == NPos || selectedRow >= m_visibleIndices.size())
    return {};
  size_t modIndex = m_visibleIndices[selectedRow];
  if (modIndex >= m_mods.size())
    return {};
  return modIndex;
}

String ModsMenu::formatModRowLabel(ModEntry const& mod) {
  auto assets = Root::singleton().assets();
  if (!mod.enabled) {
    return Localization::format(
        assets, "modsMenu.rowOffFormat", "^#888888;[OFF] <name>^reset;", {{"name", mod.friendlyName}});
  }
  if (mod.isLocalOnly) {
    return Localization::format(
        assets, "modsMenu.rowLocalFormat", "^#88ccff;[L]^reset; <name>", {{"name", mod.friendlyName}});
  }
  return mod.friendlyName;
}

void ModsMenu::update(float dt) {
  Pane::update(dt);

  size_t selectedItem = m_modList->selectedItem();
  if (selectedItem != m_lastSelectedIndex) {
    m_lastSelectedIndex = selectedItem;
    updateSelectionUi();
  }
}

void ModsMenu::updateSelectionUi() {
  auto modIndex = selectedModIndex();
  if (!modIndex) {
    if (m_modName) m_modName->setText("");
    if (m_modAuthor) m_modAuthor->setText("");
    if (m_modVersion) m_modVersion->setText("");
    if (m_modPath) m_modPath->setText("");
    if (m_modDescription) m_modDescription->setText("");
    m_linkButton->setEnabled(false);
    m_copyLinkButton->setEnabled(false);
    if (m_enabledCheckbox) {
      m_enabledCheckbox->setChecked(false);
      m_enabledCheckbox->setEnabled(false);
    }
    if (m_localOnlyCheckbox) {
      m_localOnlyCheckbox->setChecked(false);
      m_localOnlyCheckbox->setEnabled(false);
    }
    return;
  }

  auto const& mod = m_mods.at(*modIndex);
  if (m_modName) m_modName->setText(mod.friendlyName);
  if (m_modAuthor) m_modAuthor->setText(mod.author);
  if (m_modVersion) m_modVersion->setText(mod.version);
  if (m_modPath) m_modPath->setText(mod.sourcePath);

  String desc = mod.description;
  if (mod.workshopId) {
    desc = Localization::format(
        Root::singleton().assets(),
        "modsMenu.workshopHeaderFormat",
        "[Steam Workshop #<id>]\n<description>",
        {{"id", *mod.workshopId}, {"description", desc}});
  }
  if (m_modDescription)
    m_modDescription->setText(desc);

  m_linkButton->setEnabled(!mod.link.empty());
  m_copyLinkButton->setEnabled(!mod.link.empty());

  if (m_enabledCheckbox) {
    m_enabledCheckbox->setChecked(mod.enabled);
    m_enabledCheckbox->setEnabled(!mod.isCore);
  }
  if (m_localOnlyCheckbox) {
    m_localOnlyCheckbox->setChecked(mod.isLocalOnly);
    m_localOnlyCheckbox->setEnabled(!mod.isCore && (bool)m_profileManager);
  }
}

void ModsMenu::toggleSelectedEnabled() {
  size_t selectedRow = m_modList->selectedItem();
  auto modIndex = selectedModIndex();
  if (!modIndex)
    return;

  auto& mod = m_mods.at(*modIndex);
  if (mod.isCore)
    return;

  mod.enabled = m_enabledCheckbox->isChecked();
  if (mod.enabled)
    m_pendingDisabledPaths.remove(mod.sourcePath);
  else
    m_pendingDisabledPaths.add(mod.sourcePath);

  if (auto item = m_modList->itemAt(selectedRow))
    item->fetchChild<LabelWidget>("name")->setText(formatModRowLabel(mod));

  m_hasPendingChanges = true;
  if (m_applyButton)
    m_applyButton->setEnabled(true);
  if (m_applyToSaveButton && m_profileManager)
    m_applyToSaveButton->setEnabled(true);
  updateBulkToggleButtons();
  setStatus(Localization::getString(
      Root::singleton().assets(), "modsMenu.pendingChanges", "^yellow;Pending: Apply (isolate) or Apply to Save"));
}

void ModsMenu::updateBulkToggleButtons() {
  bool anyNonLocalEnabled = false;
  bool anyNonLocalExists = false;
  bool anyModEnabled = false;
  bool anyModExists = false;

  for (auto const& mod : m_mods) {
    if (mod.isCore)
      continue;
    anyModExists = true;
    if (mod.enabled)
      anyModEnabled = true;
    if (!mod.isLocalOnly) {
      anyNonLocalExists = true;
      if (mod.enabled)
        anyNonLocalEnabled = true;
    }
  }

  auto assets = Root::singleton().assets();
  if (m_toggleNonLocalButton) {
    m_toggleNonLocalButton->setEnabled(anyNonLocalExists);
    m_toggleNonLocalButton->setText(anyNonLocalEnabled
                                        ? Localization::getString(assets, "modsMenu.toggleNonLocalOff", "Non-Local: Off")
                                        : Localization::getString(assets, "modsMenu.toggleNonLocalOn", "Non-Local: On"));
  }
  if (m_toggleAllModsButton) {
    m_toggleAllModsButton->setEnabled(anyModExists);
    m_toggleAllModsButton->setText(anyModEnabled
                                       ? Localization::getString(assets, "modsMenu.toggleAllModsOff", "All Mods: Off")
                                       : Localization::getString(assets, "modsMenu.toggleAllModsOn", "All Mods: On"));
  }
}

void ModsMenu::toggleAllNonLocal() {
  bool anyNonLocalEnabled = false;
  for (auto const& mod : m_mods) {
    if (!mod.isCore && !mod.isLocalOnly && mod.enabled) {
      anyNonLocalEnabled = true;
      break;
    }
  }
  bool targetEnabled = !anyNonLocalEnabled;

  size_t changedCount = 0;
  for (auto& mod : m_mods) {
    if (mod.isCore || mod.isLocalOnly)
      continue;
    if (mod.enabled != targetEnabled) {
      mod.enabled = targetEnabled;
      ++changedCount;
    }
    if (mod.enabled)
      m_pendingDisabledPaths.remove(mod.sourcePath);
    else
      m_pendingDisabledPaths.add(mod.sourcePath);
  }

  if (changedCount == 0)
    return;

  for (size_t row = 0; row < m_visibleIndices.size(); ++row) {
    if (auto item = m_modList->itemAt(row))
      item->fetchChild<LabelWidget>("name")->setText(formatModRowLabel(m_mods[m_visibleIndices[row]]));
  }
  updateSelectionUi();
  updateBulkToggleButtons();

  m_hasPendingChanges = true;
  if (m_applyButton)
    m_applyButton->setEnabled(true);
  if (m_applyToSaveButton && m_profileManager)
    m_applyToSaveButton->setEnabled(true);
  auto assets = Root::singleton().assets();
  setStatus(targetEnabled
                ? Localization::format(assets, "modsMenu.pendingNonLocalEnabled", "^yellow;Enabled <count> non-local (Apply / Apply to Save)", {{"count", toString(changedCount)}})
                : Localization::format(assets, "modsMenu.pendingNonLocalDisabled", "^yellow;Disabled <count> non-local (Apply / Apply to Save)", {{"count", toString(changedCount)}}));
}

void ModsMenu::toggleAllMods() {
  bool anyModEnabled = false;
  for (auto const& mod : m_mods) {
    if (!mod.isCore && mod.enabled) {
      anyModEnabled = true;
      break;
    }
  }
  bool targetEnabled = !anyModEnabled;

  size_t changedCount = 0;
  for (auto& mod : m_mods) {
    if (mod.isCore)
      continue;
    if (mod.enabled != targetEnabled) {
      mod.enabled = targetEnabled;
      ++changedCount;
    }
    if (mod.enabled)
      m_pendingDisabledPaths.remove(mod.sourcePath);
    else
      m_pendingDisabledPaths.add(mod.sourcePath);
  }

  if (changedCount == 0)
    return;

  for (size_t row = 0; row < m_visibleIndices.size(); ++row) {
    if (auto item = m_modList->itemAt(row))
      item->fetchChild<LabelWidget>("name")->setText(formatModRowLabel(m_mods[m_visibleIndices[row]]));
  }
  updateSelectionUi();
  updateBulkToggleButtons();

  m_hasPendingChanges = true;
  if (m_applyButton)
    m_applyButton->setEnabled(true);
  if (m_applyToSaveButton && m_profileManager)
    m_applyToSaveButton->setEnabled(true);
  auto assets = Root::singleton().assets();
  setStatus(targetEnabled
                ? Localization::format(assets, "modsMenu.pendingAllEnabled", "^yellow;Enabled <count> mods (Apply / Apply to Save)", {{"count", toString(changedCount)}})
                : Localization::format(assets, "modsMenu.pendingAllDisabled", "^yellow;Disabled <count> mods (Apply / Apply to Save)", {{"count", toString(changedCount)}}));
}

void ModsMenu::toggleSelectedLocalOnly() {
  size_t selectedRow = m_modList->selectedItem();
  auto modIndex = selectedModIndex();
  if (!modIndex || !m_profileManager)
    return;

  auto& mod = m_mods.at(*modIndex);
  if (mod.isCore)
    return;

  mod.isLocalOnly = m_localOnlyCheckbox->isChecked();
  mod.localOnlyAutoDetected = false;
  m_profileManager->setLocalOnlyOverride(mod.id, mod.isLocalOnly);
  if (auto activeProfile = m_profileManager->profileById(m_profileManager->activeProfileId())) {
    activeProfile->localOnlyModIds = ModProfileManager::extractLocalOnlyModIds(m_mods);
    m_profileManager->upsertProfile(*activeProfile);
  }
  m_profileManager->save();

  if (auto item = m_modList->itemAt(selectedRow))
    item->fetchChild<LabelWidget>("name")->setText(formatModRowLabel(mod));

  updateBulkToggleButtons();

  // Immediately re-resolve save profile for the updated non-local mod set.
  auto activeNonLocal = ModProfileManager::extractActiveNonLocalModIds(m_mods);
  auto dirs = m_profileManager->resolveActiveSaveDirectories(activeNonLocal);
  if (m_onSaveSwap)
    m_onSaveSwap(dirs);
  auto assets = Root::singleton().assets();
  String slotText = dirs.usesLegacyRoot
                        ? Localization::getString(assets, "modsMenu.defaultSaveName", "default")
                        : dirs.combinationKey;
  setStatus(mod.isLocalOnly
                ? Localization::format(assets, "modsMenu.localOnlyToggledOn", "Local=ON -> <slot>", {{"slot", slotText}})
                : Localization::format(assets, "modsMenu.localOnlyToggledOff", "Local=OFF -> <slot>", {{"slot", slotText}}));
}

void ModsMenu::applyChanges(bool keepCurrentSave) {
  auto& root = Root::singleton();
  try {
    SaveDirectories beforeDirs;
    if (keepCurrentSave && m_profileManager) {
      auto beforeMods = m_profileManager->discoverMods(
          root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
      auto beforeNonLocal = ModProfileManager::extractActiveNonLocalModIds(beforeMods);
      beforeDirs = m_profileManager->resolveActiveSaveDirectories(beforeNonLocal);
    }

    auto reloadResult = root.setDisabledAssetSources(m_pendingDisabledPaths);
    m_hasPendingChanges = false;
    auto assets = root.assets();
    // bool loadedOnlyBase = assets && assets->settings().loadedOnlyBase;
    if (m_applyButton)
      m_applyButton->setEnabled(true /* loadedOnlyBase */);
    if (m_applyToSaveButton)
      m_applyToSaveButton->setEnabled(/* loadedOnlyBase && */ (bool)m_profileManager);

    if (m_profileManager) {
      auto updatedMods = m_profileManager->discoverMods(
          root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
      auto enabledIds = ModProfileManager::extractEnabledModIds(updatedMods);
      auto localOnlyIds = ModProfileManager::extractLocalOnlyModIds(updatedMods);
      auto activeNonLocal = ModProfileManager::extractActiveNonLocalModIds(updatedMods);

      SaveDirectories dirs;
      String statusTarget;
      if (keepCurrentSave) {
        auto [updatedProfile, keptDirs] = m_profileManager->updateActiveSaveModList(
            enabledIds, localOnlyIds, activeNonLocal, beforeDirs);
        dirs = std::move(keptDirs);
        statusTarget = Localization::format(
            assets, "modsMenu.saveKeptTarget", "Save kept: <name>", {{"name", updatedProfile.name}});
      } else {
        // Keep activeProfileId (and any customSaveSlot) only if the non-local mod combination still matches it.
        Maybe<String> activeCustomSlot;
        if (auto activeProfile = m_profileManager->profileById(m_profileManager->activeProfileId())) {
          StringSet profileLocalSet = StringSet::from(activeProfile->localOnlyModIds);
          StringList profileNonLocal;
          for (auto const& id : activeProfile->enabledModIds) {
            if (!profileLocalSet.contains(id) && !m_profileManager->localOnlyOverride(id).value(false))
              profileNonLocal.append(id);
          }
          if (ModProfileManager::computeModCombinationKey(profileNonLocal) == ModProfileManager::computeModCombinationKey(activeNonLocal)) {
            if (activeProfile->customSaveSlot && !activeProfile->customSaveSlot->empty())
              activeCustomSlot = activeProfile->customSaveSlot;
          } else {
            m_profileManager->setActiveProfileId("");
          }
        }
        dirs = m_profileManager->resolveSaveDirectories(activeNonLocal, activeCustomSlot);
        statusTarget = dirs.usesLegacyRoot
                           ? Localization::getString(assets, "modsMenu.defaultSaveName", "default")
                           : dirs.combinationKey;
      }

      // Persist the user's applied mod list so future boots load this exact list rather than all Steam subscriptions.
      m_profileManager->setBootModSelection(enabledIds, root.disabledAssetSources());
      m_profileManager->save();

      if (m_onSaveSwap)
        m_onSaveSwap(dirs);
      refreshModList();
      setStatus(Localization::format(
          root.assets(),
          "modsMenu.appliedWithSave",
          "+<added> / -<removed> in <ms>ms (<target>)",
          {{"added", toString(reloadResult.assetDelta.addedSources.size())},
              {"removed", toString(reloadResult.assetDelta.removedSources.size())},
              {"ms", strf("{:.0f}", reloadResult.totalElapsedMs)},
              {"target", statusTarget}}));
    } else {
      refreshModList();
      setStatus(Localization::format(
          root.assets(),
          "modsMenu.appliedNoProfile",
          "+<added> / -<removed> in <ms>ms",
          {{"added", toString(reloadResult.assetDelta.addedSources.size())},
              {"removed", toString(reloadResult.assetDelta.removedSources.size())},
              {"ms", strf("{:.0f}", reloadResult.totalElapsedMs)}}));
    }
  } catch (std::exception const& e) {
    Logger::error("[xSB] ModsMenu: Granular mod reload failed, reloading again with only base and xStarbound assets: {}", e.what());
    // FezzedOne: Implicitly forces a full, from-scratch reload if mods were loaded, but avoids redundancy if the base-assets-only reload
    // was already done.
    GameObjectRegistry::cleanUpRegistry();
    root.reload(true);
    root.fullyLoad();
    if (m_applyButton)
      m_applyButton->setEnabled(true);
    if (m_applyToSaveButton && m_profileManager)
      m_applyToSaveButton->setEnabled(true);
    setStatus(Localization::getString(
        root.assets(), "modsMenu.reloadError", "^red;Reload error (check log); mods not loaded"));
  }
}

String ModsMenu::bestModName(JsonObject const& metadata, String const& sourcePath) {
  if (auto ptr = metadata.ptr("friendlyName"))
    return ptr->isType(Json::Type::String) ? ptr->toString() : ptr->repr();
  if (auto ptr = metadata.ptr("name"))
    return ptr->isType(Json::Type::String) ? ptr->toString() : ptr->repr();
  String baseName = File::baseName(sourcePath);
  if (baseName.contains("."))
    baseName.rextract(".");
  return baseName;
}

void ModsMenu::openLink() {
  auto modIndex = selectedModIndex();
  if (!modIndex)
    return;

  String link = m_mods.at(*modIndex).link;
  if (link.empty())
    return;

  auto& guiContext = GuiContext::singleton();
  if (auto desktopService = guiContext.applicationController()->desktopService())
    desktopService->openUrl(link);
  else
    guiContext.setClipboard(link);
}

void ModsMenu::openWorkshop() {
  try {
    auto assets = Root::singleton().assets();
    auto& guiContext = GuiContext::singleton();
    if (auto desktopService = guiContext.applicationController()->desktopService()) {
      String url = SteamWorkshopClient::workshopHomeUrl();
      if (assets->assetExists("/interface/modsmenu/modsmenu.config")) {
        auto cfg = assets->json("/interface/modsmenu/modsmenu.config");
        if (auto webLink = cfg.optString("workshopWebLink"); webLink && !webLink->empty())
          url = *webLink;
        else if (auto wsLink = cfg.optString("workshopLink"); wsLink && !wsLink->empty())
          url = *wsLink;
      }
      desktopService->openUrl(url);
    }
  } catch (std::exception const& e) {
    Logger::warn("ModsMenu: Failed to open Steam Workshop: {}", e.what());
    setStatus(Localization::getString(Root::singleton().assets(), "modsMenu.failedOpenWorkshop", "^red;Failed to open Workshop"));
  }
}

String ModsMenu::statusText() const {
  return m_statusLabel ? m_statusLabel->text() : String();
}

void ModsMenu::setStatus(String const& text) {
  if (m_statusLabel)
    m_statusLabel->setText(text);
}

} // namespace Star
