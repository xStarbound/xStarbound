#ifndef STAR_MODS_MENU_HPP
#define STAR_MODS_MENU_HPP

#include "StarModProfileManager.hpp"
#include "StarPane.hpp"

#include <functional>

namespace Star {

STAR_CLASS(LabelWidget);
STAR_CLASS(ButtonWidget);
STAR_CLASS(CanvasWidget);
STAR_CLASS(ListWidget);
STAR_CLASS(TextBoxWidget);
STAR_CLASS(PaneManager);

class ModsMenu : public Pane {
public:
  using SaveSwapCallback = std::function<void(SaveDirectories const&)>;

  enum class SortMode {
    Default,
    Name,
    Author
  };

  ModsMenu(PaneManager* paneManager = nullptr, ModProfileManagerPtr profileManager = {}, SaveSwapCallback onSaveSwap = {});

  void show() override;
  void update(float dt) override;

  String statusText() const;
  void setStatus(String const& text);
  void refreshModList();
  void notifyFilesystemDirty();

private:
  static String bestModName(JsonObject const& metadata, String const& sourcePath);
  static String formatModRowLabel(ModEntry const& mod);
  static String sortModeCaption(SortMode mode);

  void layoutDynamicControls();
  void rebuildVisibleList(Maybe<String> const& preserveSourcePath = {});
  void onSearchChanged();
  void cycleSortMode();
  Maybe<size_t> selectedModIndex() const;
  void updateSelectionUi();
  void updateBulkToggleButtons();
  void toggleSelectedEnabled();
  void toggleSelectedLocalOnly();
  void toggleAllNonLocal();
  void toggleAllMods();
  void applyChanges(bool keepCurrentSave = false);
  void openLink();
  void openWorkshop();

  PaneManager* m_paneManager;
  ModProfileManagerPtr m_profileManager;
  SaveSwapCallback m_onSaveSwap;

  List<ModEntry> m_mods;
  List<size_t> m_visibleIndices;
  StringSet m_pendingDisabledPaths;
  String m_searchQuery;
  SortMode m_sortMode = SortMode::Default;
  size_t m_lastSelectedIndex = NPos;
  bool m_hasPendingChanges = false;

  ListWidgetPtr m_modList;
  CanvasWidgetPtr m_searchBarCanvas;
  TextBoxWidgetPtr m_searchInput;
  ButtonWidgetPtr m_sortButton;
  LabelWidgetPtr m_modName;
  LabelWidgetPtr m_modAuthor;
  LabelWidgetPtr m_modVersion;
  LabelWidgetPtr m_modPath;
  LabelWidgetPtr m_modDescription;
  LabelWidgetPtr m_statusLabel;

  ButtonWidgetPtr m_linkButton;
  ButtonWidgetPtr m_copyLinkButton;
  ButtonWidgetPtr m_enabledCheckbox;
  ButtonWidgetPtr m_localOnlyCheckbox;
  ButtonWidgetPtr m_toggleNonLocalButton;
  ButtonWidgetPtr m_toggleAllModsButton;
  ButtonWidgetPtr m_applyButton;
  ButtonWidgetPtr m_applyToSaveButton;
  ButtonWidgetPtr m_workshopButton;
};

} // namespace Star

#endif
