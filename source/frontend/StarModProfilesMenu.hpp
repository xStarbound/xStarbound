#ifndef STAR_MOD_PROFILES_MENU_HPP
#define STAR_MOD_PROFILES_MENU_HPP

#include "StarModProfileManager.hpp"
#include "StarPane.hpp"

#include <functional>

namespace Star {

STAR_CLASS(ButtonWidget);
STAR_CLASS(LabelWidget);
STAR_CLASS(ListWidget);
STAR_CLASS(TextBoxWidget);
STAR_CLASS(ModProfilesMenu);

// Modal menu for creating, switching, and deleting modpacks/profiles, toggling
// per-mod-combination save isolation, and syncing lists with Steam Workshop Collections.
class ModProfilesMenu : public Pane {
public:
  using ApplyProfileCallback = std::function<void(ModProfile const& profile, SaveDirectories const& saveDirs)>;

  ModProfilesMenu(ModProfileManagerPtr profileManager, ApplyProfileCallback onProfileApplied);

  void show() override;
  void update(float dt) override;

private:
  void refreshProfileList(Maybe<String> const& selectProfileId = {});
  void updateSelectedDetails();
  void saveCurrentProfile();
  void renameSelectedProfile();
  void loadSelectedProfile();
  void duplicateSelectedProfile();
  void deleteSelectedProfile();
  void syncSteamCollection();
  void toggleSaveIsolation();
  void setStatus(String const& text);

  ModProfileManagerPtr m_profileManager;
  ApplyProfileCallback m_onProfileApplied;

  List<ModProfile> m_profiles;
  size_t m_lastSelectedIndex = NPos;

  ListWidgetPtr m_profileList;
  TextBoxWidgetPtr m_profileNameInput;
  TextBoxWidgetPtr m_collectionInput;
  ButtonWidgetPtr m_isolateSavesCheckbox;
  ButtonWidgetPtr m_renameProfileButton;
  ButtonWidgetPtr m_loadProfileButton;
  ButtonWidgetPtr m_duplicateProfileButton;
  ButtonWidgetPtr m_deleteProfileButton;
  LabelWidgetPtr m_profileInfoLabel;
  LabelWidgetPtr m_statusLabel;
};

} // namespace Star

#endif
