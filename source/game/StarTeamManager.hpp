#ifndef STAR_TEAMMANAGER_HPP
#define STAR_TEAMMANAGER_HPP

#include "StarDamageTypes.hpp"
#include "StarDrawable.hpp"
#include "StarJsonRpc.hpp"
#include "StarThread.hpp"
#include "StarUuid.hpp"
#include "StarWarping.hpp"

namespace Star {

STAR_CLASS(TeamManager);

// @Lonaasan: Added security for team invites.
// @FezzedOne: Team invite security settings moved under `"buildPermissionSettings"` and default to `false`. xServerHelper now has a warning for these disabled security settings.

class TeamManager {
public:
  TeamManager();

  void updateSecuritySettings();

  JsonRpcHandlers rpcHandlers();

  JsonRpcHandlers authenticatedRpcHandlers(Uuid const& callerUuid);

  void setConnectedPlayers(StringMap<List<Uuid>> const& connectedPlayers);
  void playerDisconnected(Uuid const& playerUuid);

  TeamNumber getPvpTeam(Uuid const& playerUuid);
  HashMap<Uuid, TeamNumber> getPvpTeams();
  Maybe<Uuid> getTeam(Uuid const& playerUuid) const;

  // Script-facing team management for universe server Lua (see `universe.createTeam` and friends).
  // These bypass invitations and `"secureTeams"` checks, since they're only callable by server-side scripts. Gated behind
  // `"allowScriptedTeams"` in the server config.
  Maybe<Uuid> scriptCreateTeam(Uuid const& leaderUuid);
  bool scriptAddToTeam(Uuid const& playerUuid, Uuid const& teamUuid);
  bool scriptRemoveFromTeam(Uuid const& playerUuid);
  bool scriptMakeLeader(Uuid const& playerUuid);
  // Returns the leader's UUID and all member UUIDs (leader included), or nothing if no such team exists.
  Maybe<pair<Uuid, List<Uuid>>> scriptTeamInfo(Uuid const& teamUuid);

private:
  struct TeamMember {
    String name;
    int entity;
    float healthPercentage;
    float energyPercentage;
    WorldId world;
    Vec2F position;
    WarpMode warpMode;

    List<Drawable> portrait;
  };

  struct Team {
    Uuid leaderUuid;
    TeamNumber pvpTeamNumber;

    Map<Uuid, TeamMember> members;
  };

  struct Invitation {
    Uuid inviterUuid;
    String inviterName;
  };

  struct PolledInvitation {
    Uuid inviterUuid;
    double polledAt;
  };

  void purgeInvitationsFor(Uuid const& playerUuid);
  void purgeInvitationsFrom(Uuid const& playerUuid);
  void expirePolledInvitations();

  bool playerWithUuidExists(Uuid const& playerUuid) const;

  Uuid createTeam(Uuid const& leaderUuid);
  bool addToTeam(Uuid const& playerUuid, Uuid const& teamUuid);
  bool removeFromTeam(Uuid const& playerUuid, Uuid const& teamUuid);

  RecursiveMutex m_mutex;
  Map<Uuid, Team> m_teams;
  StringMap<List<Uuid>> m_connectedPlayers;
  Map<Uuid, Invitation> m_invitations;
  Map<Uuid, PolledInvitation> m_polledInvitations;

  unsigned m_maxTeamSize;
  double m_polledInvitationTimeout;
  bool m_secureTeams;

  TeamNumber m_pvpTeamCounter;

  Json fetchTeamStatus(Json const& args);
  Json updateStatus(Json const& args);
  Json invite(Json const& args);
  Json pollInvitation(Json const& args);
  Json acceptInvitation(Json const& args);
  Json removeFromTeam(Json const& args);
  Json makeLeader(Json const& args);
};

} // namespace Star

#endif
