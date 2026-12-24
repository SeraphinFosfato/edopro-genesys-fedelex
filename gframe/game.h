#ifndef GAME_H
#define GAME_H

#include <unordered_map>
#include <vector>
#include <list>
#include <deque>
#include <atomic>
#include <chrono>
#include <optional>
#include "materials.h"
#include "settings_window.h"
#include "config.h"
#include "common.h"
#include "mysignal.h"
#include <SColor.h>
#include <rect.h>
#include <EGUIElementTypes.h>
#include "image_manager.h"
#include "client_field.h"
#include "deck_con.h"
#include "menu_handler.h"
#include "discord_wrapper.h"
#include "windbot_panel.h"
#include "ocgapi_types.h"
// FASE 27.2: serve il tipo dell'esito della verifica della chiave
// (TitleCheckin::CredentialCheckResult) nella firma di
// FinishTitleCredentialCheck. L'header non tira dentro irrlicht ne' altro:
// solo std e gli wrapper epro_*.
#include "title_checkin.h"
// FASE 59 — design/blocco-online.md. Same reasoning as title_checkin.h just
// above: these three are pure, gframe-independent predicates (see each
// header's own comment), so including them costs nothing here and lets
// Game own the stateful pieces (the latch, the grace clock) that need a
// long-lived object to live in.
#include "online_gate.h"
#include "judge_client.h"
#include "grace_period.h"
#include "rilevamento_blocco.h"
#include "segnalazione.h"

struct unzip_payload;
class CGUISkinSystem;
class IProgressBar;
namespace irr {
	class IrrlichtDevice;
	namespace gui {
		class IGUIElement;
		class CGUIFileSelectListBox;
		class CGUITTFont;
		class CGUIImageButton;
		class CGUIWindowedTabControl;
		class Panel;
		class IGUIComboBox;
		class IGUIContextMenu;
		class IGUIEditBox;
		class IGUITabControl;
		class IGUIEnvironment;
		class IGUITable;
		class IGUITab;
		class IGUIScrollBar;
		class IGUIListBox;
		class IGUIButton;
		class IGUIScrollBar;
		class IGUIImage;
	}
	namespace video {
		class IVideoDriver;
		struct S3DVertex;
		class ITexture;
	}
	namespace io {
		class IFileSystem;
	}
	namespace scene {
		class ISceneManager;
		class ICameraSceneNode;
	}
}
namespace ygo {
// FASE 131b (segnala_problema.cpp): marcatore `chiusura_pulita`, scritto da edopro_main
void SegnalaAvvioClient();
void SegnalaChiusuraPulita();

class GitRepo;

struct DuelInfo {
	bool isInDuel;
	bool isStarted;
	bool isReplay;
	bool isOldReplay;
	bool isCatchingUp;
	bool checkRematch;
	bool isFirst;
	bool isTeam1;
	bool isRelay;
	bool isInLobby;
	// FASE 75, design/decisioni.md D251, design/server-duelli.md §13.2's
	// "strada A adesso (solo nel client)": true only for a room entered
	// through a fedelex:// table link (DuelClient::JoinFromDeepLink), reset
	// to false by every DuelClient::StartClient() call so it can never leak
	// from one connection into the next. A client-only, client-trusted
	// flag — nothing on the server enforces it (that is "strada B dopo" in
	// D251, not built here) — so it hides optional-activation indicators
	// and questions for THIS client's own display only (gframe/duelclient.cpp,
	// MSG_SELECT_CHAIN), never changes what the server accepts as a
	// response.
	bool isTournamentRoom;
	// FASE 76b, design/server-duelli.md §13.6 punto 5: true from the
	// moment a tournament-room connection is lost mid-duel (gframe/
	// duelclient.cpp's INTERNAL_HANDLE_CONNECTION_END handling) until the
	// client either rejoins (STOC_CATCHUP's "false" arrives — the same
	// signal already used for a spectator catching up to a live duel) or
	// gets an explicit JOINERROR that means this seat's table is closed
	// for good. Drives the blocking overlay (wReconnecting), gates
	// DuelClient::TournamentReconnectTick() (called every frame from
	// Game::MainLoop while this is true), and — through gframe/
	// tournament_mode.h's ReconnectBlocksInput — makes
	// ClientField::OnEvent swallow every keyboard/mouse event. Never true
	// outside a tournament room: nothing sets it unless isTournamentRoom
	// was already true at the moment of the drop.
	bool isAwaitingReconnect;
	bool isSingleMode;
	bool isHandTest;
	bool compat_mode;
	bool legacy_race_size;
	bool is_shuffling;
	int current_player[2];
	int lp[2];
	int startlp;
	int duel_field;
	uint64_t duel_params;
	int turn;
	// FASE 91: state of the top-right duel HUD box (Game::DrawDuelHud). hud_phase 0 none,1 DP,2 SP,3 M1,4 BP,5 M2,6 EP;
	// hud_action 0 none,1 Summon,2 OnSummon,3 Attack,4 StartDMG,5 MiddleDMG,6 EndDMG,7 StartBattle,8 EndBattle,9 EndMain.
	// hud_turn_player is the local-relative player (0 = you); no longer shown.
	uint8_t hud_phase, hud_action, hud_turn_player;
	uint8_t curMsg;
	int team1;
	int team2;
	int best_of;
	std::vector<std::wstring> selfnames;
	std::vector<std::wstring> opponames;
	std::wstring strLP[2];
	std::wstring vic_string;
	uint8_t player_type;
	uint8_t time_player;
	uint16_t time_limit;
	uint16_t time_left[2];
	DiscordWrapper::DiscordSecret secret;
	bool isReplaySwapped;
	bool HasFieldFlag(uint64_t flag) const {
		return (flag & duel_params) == flag;
	}
	uint8_t GetPzoneIndex(uint8_t seq) const {
		if(seq > 1)
			return 0;
		if(HasFieldFlag(DUEL_SEPARATE_PZONE)) // 6 and 7
			return seq + 6;
		if(HasFieldFlag(DUEL_3_COLUMNS_FIELD))// 1 and 3
			return seq * 2 + 1;
		return seq * 4;					      // 0 and 4
	}
};

struct FadingUnit {
	bool signalAction;
	bool isFadein;
	float fadingFrame;
	int autoFadeoutFrame;
	irr::gui::IGUIElement* guiFading;
	irr::core::recti fadingSize;
	irr::core::vector2di fadingUL;
	irr::core::vector2di fadingLR;
	irr::core::vector2di fadingDest;
	bool wasEnabled;
};

struct info_panel_elements {
	//card image
	irr::gui::IGUIStaticText* wCardImg;
	irr::gui::IGUIImage* imgCard;
	//infos
	int infosExpanded; //0: not expanded, 1: expanded and to be shown as expanded, 2: expanded but not to be shown as expanded
	irr::gui::IGUITabControl* wInfos;
	irr::gui::IGUIStaticText* stName;
	irr::gui::IGUIStaticText* stInfo;
	irr::gui::IGUIStaticText* stDataInfo;
	irr::gui::IGUIStaticText* stSetName;
	irr::gui::IGUIStaticText* stPasscodeScope;
	irr::gui::IGUIStaticText* stText;

	irr::gui::IGUITab* tabLog;
	irr::gui::IGUIListBox* lstLog;
	irr::gui::IGUITab* tabChat;
	irr::gui::IGUIListBox* lstChat;
	irr::gui::IGUIButton* btnClearLog;
	irr::gui::IGUIButton* btnExpandLog;
	irr::gui::IGUIButton* btnClearChat;
	irr::gui::IGUIButton* btnExpandChat;
	irr::gui::IGUITab* tabRepositories;
	irr::gui::IGUIContextMenu* mTabRepositories;
	irr::gui::Panel* tabSystem;
	SettingsPane tabSettings;
	irr::gui::IGUIButton* btnTabShowSettings;
};

struct main_menu_panel_elements {
	//main menu
	int mainMenuLeftX;
	int mainMenuRightX;
	irr::gui::IGUIWindow* wMainMenu;
	irr::gui::IGUIWindow* wCommitsLog;
	irr::gui::IGUIContextMenu* mTopMenu;
	irr::gui::IGUIContextMenu* mRepositoriesInfo;
	irr::gui::IGUIContextMenu* mAbout;
	irr::gui::IGUIWindow* wAbout;
	irr::gui::IGUIStaticText* stAbout;
	irr::gui::IGUIContextMenu* mVersion;
	irr::gui::IGUIWindow* wVersion;
	irr::gui::IGUIStaticText* stVersion;
	irr::gui::IGUIStaticText* stCoreVersion;
	irr::gui::IGUIStaticText* stExpectedCoreVersion;
	irr::gui::IGUIStaticText* stCompatVersion;
	irr::gui::IGUIButton* btnOnlineMode;
	irr::gui::IGUIButton* btnLanMode;
	irr::gui::IGUIButton* btnSingleMode;
	irr::gui::IGUIButton* btnReplayMode;
	irr::gui::IGUIButton* btnTestMode;
	irr::gui::IGUIButton* btnDeckEdit;
	irr::gui::IGUIButton* btnModeExit;
	irr::gui::IGUIButton* btnCommitLogExit;
	irr::gui::IGUIStaticText* stCommitLog;
	irr::gui::IGUICheckBox* chkCommitLogExpand;
	irr::gui::IGUIButton* btnTitleAuth; // FASE 4f, §12: label toggles Login/Logout
};

struct title_auth_panel_elements {
	// FASE 4f (§12): credential entry, opened from btnTitleAuth or
	// automatically once at startup when no credential is stored yet.
	irr::gui::IGUIWindow* wTitleAuth;
	irr::gui::IGUIEditBox* ebTitleCredential;
	// FASE 27.3: l'indirizzo del bot in una casella invece che in
	// un'etichetta, perche' da un'etichetta non si copia. In una finestra
	// dove si chiede di incollare qualcosa, un URL non copiabile e' una
	// presa in giro — e il tester del 2026-09-25 il bot lo doveva proprio
	// raggiungere.
	irr::gui::IGUIEditBox* ebTitleBotLink;
	// FASE 27.2: l'esito della verifica, e la frase "sto verificando"
	// durante i dieci secondi. Non e' rifinitura: una finestra che non dice
	// niente per dieci secondi e' lo stesso difetto che questa fase toglie.
	irr::gui::IGUIStaticText* stTitleAuthStatus;
	irr::gui::IGUIButton* btnTitleAuthSave;
	irr::gui::IGUIButton* btnTitleAuthCancel;
	// FASE 88A: decklist upload for an online tournament (fedelex://lista).
	irr::gui::IGUIWindow* wDecklist;
	irr::gui::IGUIStaticText* stDecklistHeader;
	irr::gui::IGUIComboBox* cbDecklistDeck;
	irr::gui::IGUIStaticText* stDecklistCounts;
	irr::gui::IGUIListBox* lstDecklistCards;
	irr::gui::IGUIStaticText* stDecklistStatus;
	irr::gui::IGUIButton* btnDecklistSend;
	irr::gui::IGUIButton* btnDecklistCancel;
};

struct lan_panel_elements {
	//lan
	irr::gui::IGUIWindow* wLanWindow;
	irr::gui::IGUIEditBox* ebNickName;
	irr::gui::IGUIListBox* lstHostList;
	irr::gui::IGUIButton* btnLanRefresh;
	irr::gui::IGUIEditBox* ebJoinHost;
	irr::gui::IGUIEditBox* ebJoinPort;
	irr::gui::IGUIEditBox* ebJoinPass;
	irr::gui::IGUIButton* btnJoinHost;
	irr::gui::IGUIButton* btnJoinCancel;
	irr::gui::IGUIButton* btnCreateHost;
};

struct host_creation_panel_elements {
	//create host
	irr::gui::CGUIWindowedTabControl* wtcCreateHost;
	irr::gui::IGUIWindow* wCreateHost;
	irr::gui::IGUIComboBox* cbHostLFList;
	irr::gui::IGUIButton* btnRelayMode;
	irr::gui::IGUIComboBox* cbMatchMode;
	irr::gui::IGUIComboBox* cbRule;
	irr::gui::IGUIEditBox* ebTimeLimit;
	irr::gui::IGUIEditBox* ebTeam1;
	irr::gui::IGUIEditBox* ebTeam2;
	irr::gui::IGUIEditBox* ebBestOf;
	irr::gui::IGUIEditBox* ebOnlineTeam1;
	irr::gui::IGUIEditBox* ebOnlineTeam2;
	irr::gui::IGUIEditBox* ebOnlineBestOf;
	irr::gui::IGUIEditBox* ebStartLP;
	irr::gui::IGUIEditBox* ebStartHand;
	irr::gui::IGUIEditBox* ebDrawCount;
	irr::gui::IGUIEditBox* ebServerName;
	irr::gui::IGUIEditBox* ebServerPass;
	irr::gui::IGUIButton* btnRuleCards;
	irr::gui::IGUIWindow* wRules;
	irr::gui::IGUICheckBox* chkRules[13];
	irr::gui::IGUIButton* btnRulesOK;
	irr::gui::IGUIComboBox* cbDuelRule;
	irr::gui::IGUICheckBox* chkCustomRules[7+12+8+5];
	irr::gui::IGUICheckBox* chkTypeLimit[5];
	irr::gui::IGUICheckBox* chkNoCheckDeckContent;
	irr::gui::IGUICheckBox* chkNoCheckDeckSize;
	irr::gui::IGUICheckBox* chkNoShuffleDeck;
	irr::gui::IGUICheckBox* chkTcgRulings;
	irr::gui::IGUIButton* btnHostConfirm;
	irr::gui::IGUIButton* btnHostCancel;
	irr::gui::IGUIStaticText* stHostPort;
	irr::gui::IGUIEditBox* ebHostPort;
	irr::gui::IGUIStaticText* stHostNotes;
	irr::gui::IGUIEditBox* ebHostNotes;
	irr::gui::IGUIStaticText* stVersus;
	irr::gui::IGUIStaticText* stBestof;
	//deck options
	irr::gui::IGUICheckBox* chkNoCheckDeckContentSecondary;
	irr::gui::IGUICheckBox* chkNoCheckDeckSizeSecondary;
	irr::gui::IGUICheckBox* chkNoShuffleDeckSecondary;
	irr::gui::IGUIEditBox* ebMainMin;
	irr::gui::IGUIEditBox* ebMainMax;
	irr::gui::IGUIEditBox* ebExtraMin;
	irr::gui::IGUIEditBox* ebExtraMax;
	irr::gui::IGUIEditBox* ebSideMin;
	irr::gui::IGUIEditBox* ebSideMax;
	// FASE 34: the room's points cap override — see
	// Game::PopulateGameHostWindows and design/banlist-distribution.md, "Il
	// tetto di punti: un valore della lista, una regola della stanza".
	irr::gui::IGUIEditBox* ebPointsBudget;
};

struct host_panel_elements {
	//host panel
	irr::gui::IGUIWindow* wHostPrepare;
	irr::gui::IGUIWindow* wHostPrepareR;
	irr::gui::IGUIWindow* wHostPrepareL;
	WindBotPanel gBot;
	irr::gui::IGUIStaticText* stHostCardRule;
	irr::gui::IGUIButton* btnHostPrepDuelist;
	irr::gui::IGUIButton* btnHostPrepWindBot;
	irr::gui::IGUIButton* btnHostPrepOB;
	irr::gui::IGUIStaticText* stHostPrepDuelist[6];
	irr::gui::IGUICheckBox* chkHostPrepReady[6];
	irr::gui::IGUIButton* btnHostPrepKick[6];
	irr::gui::IGUIComboBox* cbDeckSelect;
	irr::gui::IGUIStaticText* stHostPrepRule;
	irr::gui::IGUIStaticText* stHostPrepRuleR;
	irr::gui::IGUIStaticText* stHostPrepRuleL;
	irr::gui::IGUIStaticText* stHostPrepOB;
	irr::gui::IGUIStaticText* stDeckSelect;
	irr::gui::IGUIButton* btnHostPrepReady;
	irr::gui::IGUIButton* btnHostPrepNotReady;
	irr::gui::IGUIButton* btnHostPrepStart;
	irr::gui::IGUIButton* btnHostPrepCancel;
};

struct replay_panel_elements {
	//replay
	irr::gui::IGUIWindow* wReplay;
	irr::gui::CGUIFileSelectListBox* lstReplayList;
	irr::gui::IGUIStaticText* stReplayInfo;
	irr::gui::IGUICheckBox* chkYrp;
	irr::gui::IGUIButton* btnLoadReplay;
	irr::gui::IGUIButton* btnDeleteReplay;
	irr::gui::IGUIButton* btnRenameReplay;
	irr::gui::IGUIButton* btnReplayCancel;
	irr::gui::IGUIButton* btnExportDeck;
	irr::gui::IGUIButton* btnShareReplay;
	irr::gui::IGUIEditBox* ebRepStartTurn;
};

struct puzzle_panel_elements {
	//puzzle mode
	irr::gui::IGUIWindow* wSinglePlay;
	irr::gui::CGUIFileSelectListBox* lstSinglePlayList;
	irr::gui::IGUIStaticText* stSinglePlayInfo;
	irr::gui::IGUIButton* btnLoadSinglePlay;
	irr::gui::IGUIButton* btnDeleteSinglePlay;
	irr::gui::IGUIButton* btnRenameSinglePlay;
	irr::gui::IGUIButton* btnOpenSinglePlay;
	irr::gui::IGUIButton* btnShareSinglePlay;
	irr::gui::IGUIButton* btnSinglePlayCancel;
};

struct deck_edit_page_elements {
	//deck edit
	irr::gui::IGUIStaticText* wDeckEdit;
	irr::gui::IGUIComboBox* cbDBLFList;
	irr::gui::IGUIComboBox* cbDBDecks;
	// Opens the full banlist diff (design/banlist-distribution.md, "La
	// notifica" — the diff must stay consultable after the popup is
	// closed, "una voce nel menù, non solo un popup"). Same
	// window+scrollable-text+exit-button shape as wCommitsLog/stCommitLog,
	// reused instead of a new custom widget for the same reason: a wall of
	// text that can run past the box needs a scrollbar, and this codebase
	// already has that solved.
	irr::gui::IGUIButton* btnBanlistChanges;
	irr::gui::IGUIWindow* wBanlistDiff;
	irr::gui::IGUIStaticText* stBanlistDiff;
	irr::gui::IGUIButton* btnBanlistDiffExit;

	irr::gui::IGUIButton* btnHandTest;
	irr::gui::IGUIButton* btnHandTestSettings;
	irr::gui::IGUIStaticText* stHandTestSettings;
	irr::gui::IGUIWindow* wHandTest;
	irr::gui::IGUIButton* btnYdkeManage;
	irr::gui::IGUIWindow* wYdkeManage;
	irr::gui::IGUICheckBox* chkHandTestNoOpponent;
	irr::gui::IGUICheckBox* chkHandTestNoShuffle;
	irr::gui::IGUIEditBox* ebHandTestStartHand;
	irr::gui::IGUIComboBox* cbHandTestDuelRule;
	irr::gui::IGUICheckBox* chkHandTestSaveReplay;

	irr::gui::IGUIButton* btnClearDeck;
	irr::gui::IGUIButton* btnSortDeck;
	irr::gui::IGUIButton* btnShuffleDeck;
	irr::gui::IGUIButton* btnSaveDeck;
	irr::gui::IGUIButton* btnDeleteDeck;
	irr::gui::IGUIButton* btnSaveDeckAs;
	irr::gui::IGUIButton* btnRenameDeck;
	irr::gui::IGUIButton* btnSideOK;
	irr::gui::IGUIButton* btnSideShuffle;
	irr::gui::IGUIButton* btnSideSort;
	irr::gui::IGUIButton* btnSideReload;
	irr::gui::IGUIEditBox* ebDeckname;
	irr::gui::IGUIStaticText* stBanlist;
	irr::gui::IGUIStaticText* stDeck;
	irr::gui::IGUIStaticText* stCategory;
	irr::gui::IGUIStaticText* stLimit;
	irr::gui::IGUIStaticText* stAttribute;
	irr::gui::IGUIStaticText* stRace;
	irr::gui::IGUIStaticText* stAttack;
	irr::gui::IGUIStaticText* stDefense;
	irr::gui::IGUIStaticText* stCost;
	irr::gui::IGUIStaticText* stStar;
	irr::gui::IGUIStaticText* stSearch;
	irr::gui::IGUIStaticText* stScale;
	//filter
	irr::gui::IGUIStaticText* wFilter;
	irr::gui::IGUIScrollBar* scrFilter;
	irr::gui::IGUIComboBox* cbCardType;
	irr::gui::IGUIComboBox* cbCardType2;
	irr::gui::IGUIComboBox* cbRace;
	irr::gui::IGUIComboBox* cbAttribute;
	irr::gui::IGUIComboBox* cbLimit;
	irr::gui::IGUIEditBox* ebStar;
	irr::gui::IGUIEditBox* ebScale;
	irr::gui::IGUIEditBox* ebAttack;
	irr::gui::IGUIEditBox* ebDefense;
	irr::gui::IGUIEditBox* ebCardName;
	irr::gui::IGUIEditBox* ebCost1;
	irr::gui::IGUIEditBox* ebCost2;
	irr::gui::IGUIButton* btnEffectFilter;
	irr::gui::IGUIButton* btnStartFilter;
	irr::gui::IGUIButton* btnClearFilter;
	irr::gui::IGUIWindow* wCategories;
	irr::gui::IGUICheckBox* chkCategory[32];
	irr::gui::IGUIButton* btnCategoryOK;
	irr::gui::IGUIButton* btnMarksFilter;
	irr::gui::IGUIWindow* wLinkMarks;
	irr::gui::IGUIButton* btnMark[8];
	irr::gui::IGUIButton* btnMarksOK;
	irr::gui::IGUICheckBox* chkAnime;
	//sort type
	irr::gui::IGUIStaticText* wSort;
	irr::gui::IGUIComboBox* cbSortType;
};

struct server_lobby_page_elements {
	//server lobby
	bool isHostingOnline;
	irr::gui::IGUITable* roomListTable;
	irr::gui::IGUIStaticText* wRoomListPlaceholder;
	irr::gui::IGUIComboBox* serverChoice;
	irr::gui::IGUIEditBox* ebNickNameOnline;
	irr::gui::IGUIButton* btnCreateHost2;
	irr::gui::IGUIComboBox* cbFilterRule;
	irr::gui::IGUIComboBox* cbFilterBanlist;
	irr::gui::IGUIStaticText* ebRoomNameText;
	irr::gui::IGUIEditBox* ebRoomName;
	irr::gui::IGUICheckBox* chkShowPassword;
	irr::gui::IGUICheckBox* chkShowActiveRooms;
	irr::gui::IGUIButton* btnLanRefresh2;
	irr::gui::IGUIWindow* wRoomPassword;
	irr::gui::IGUIEditBox* ebRPName;
	irr::gui::IGUIButton* btnFilterRelayMode;
	irr::gui::IGUIButton* btnRPYes;
	irr::gui::IGUIButton* btnRPNo;
	irr::gui::IGUIButton* btnJoinHost2;
	irr::gui::IGUIButton* btnJoinCancel2;
};

struct game_field_elements {
	//hand
	irr::gui::IGUIWindow* wHand;
	irr::gui::CGUIImageButton* btnHand[3];
	//
	irr::gui::IGUIWindow* wFTSelect;
	irr::gui::IGUIButton* btnFirst;
	irr::gui::IGUIButton* btnSecond;
	//message
	irr::gui::IGUIWindow* wMessage;
	irr::gui::IGUIStaticText* stMessage;
	irr::gui::IGUIButton* btnMsgOK;
	//auto close message
	irr::gui::IGUIWindow* wACMessage;
	irr::gui::IGUIStaticText* stACMessage;
	//yes/no
	irr::gui::IGUIWindow* wQuery;
	irr::gui::IGUIStaticText* stQMessage;
	irr::gui::IGUIButton* btnYes;
	irr::gui::IGUIButton* btnNo;
	// FASE 76b, design/server-duelli.md §13.6 punto 5: the blocking
	// "reconnecting" overlay for a tournament room, no buttons, not
	// draggable, close button hidden -- same shape as wACMessage, which it
	// sits on top of instead of reusing (wACMessage is itself driven by
	// unrelated events, e.g. Discord's own connect/disconnect notice).
	irr::gui::IGUIWindow* wReconnecting;
	irr::gui::IGUIStaticText* stReconnecting;
	//options
	irr::gui::IGUIWindow* wOptions;
	irr::gui::IGUIStaticText* stOptions;
	irr::gui::IGUIButton* btnOptionp;
	irr::gui::IGUIButton* btnOptionn;
	irr::gui::IGUIButton* btnOptionOK;
	irr::gui::IGUIButton* btnOption[5];
	irr::gui::IGUIScrollBar* scrOption;
	//pos selection
	irr::gui::IGUIWindow* wPosSelect;
	irr::gui::CGUIImageButton* btnPSAU;
	irr::gui::CGUIImageButton* btnPSAD;
	irr::gui::CGUIImageButton* btnPSDU;
	irr::gui::CGUIImageButton* btnPSDD;
	//card selection
	irr::gui::IGUIWindow* wCardSelect;
	irr::gui::CGUIImageButton* btnCardSelect[5];
	irr::gui::IGUIStaticText* stCardPos[5];
	irr::gui::IGUIScrollBar* scrCardList;
	irr::gui::IGUIButton* btnSelectOK;
	//card display
	irr::gui::IGUIWindow* wCardDisplay;
	irr::gui::CGUIImageButton* btnCardDisplay[5];
	irr::gui::IGUIStaticText* stDisplayPos[5];
	irr::gui::IGUIScrollBar* scrDisplayList;
	irr::gui::IGUIButton* btnDisplayOK;
	//announce number
	irr::gui::IGUIWindow* wANNumber;
	irr::gui::IGUIComboBox* cbANNumber;
	irr::gui::IGUIButton* btnANNumberOK;
	//announce card
	irr::gui::IGUIWindow* wANCard;
	irr::gui::IGUIEditBox* ebANCard;
	irr::gui::IGUIListBox* lstANCard;
	irr::gui::IGUIButton* btnANCardOK;
	//announce attribute
	irr::gui::IGUIWindow* wANAttribute;
	irr::gui::IGUICheckBox* chkAttribute[7];
	//announce race
	irr::gui::IGUIWindow* wANRace;
	irr::gui::IGUICheckBox* chkRace[64];
	//cmd menu
	irr::gui::IGUIWindow* wCmdMenu;
	irr::gui::IGUIButton* btnActivate;
	irr::gui::IGUIButton* btnSummon;
	irr::gui::IGUIButton* btnSPSummon;
	irr::gui::IGUIButton* btnMSet;
	irr::gui::IGUIButton* btnSSet;
	irr::gui::IGUIButton* btnRepos;
	irr::gui::IGUIButton* btnAttack;
	irr::gui::IGUIButton* btnShowList;
	irr::gui::IGUIButton* btnOperation;
	irr::gui::IGUIButton* btnReset;
	irr::gui::IGUIButton* btnShuffle;
	//chat window
	irr::gui::IGUIWindow* wChat;
	irr::gui::IGUIListBox* lstChatLog;
	irr::gui::IGUIEditBox* ebChatInput;
	//phase button
	irr::gui::IGUIStaticText* wPhase;
	irr::gui::IGUIButton* btnDP;
	irr::gui::IGUIButton* btnSP;
	irr::gui::IGUIButton* btnM1;
	irr::gui::IGUIButton* btnBP;
	irr::gui::IGUIButton* btnM2;
	irr::gui::IGUIButton* btnEP;
	//replay control
	irr::gui::IGUIStaticText* wReplayControl;
	irr::gui::IGUIButton* btnReplayStart;
	irr::gui::IGUIButton* btnReplayPause;
	irr::gui::IGUIButton* btnReplayStep;
	irr::gui::IGUIButton* btnReplayUndo;
	irr::gui::IGUIButton* btnReplayExit;
	irr::gui::IGUIButton* btnReplaySwap;
	//surrender/leave
	irr::gui::IGUIButton* btnLeaveGame;
	//restart
	irr::gui::IGUIButton* btnRestartSingle;
	//swap
	irr::gui::IGUIButton* btnSpectatorSwap;
	//chain control
	irr::gui::IGUIButton* btnChainIgnore;
	irr::gui::IGUIButton* btnChainAlways;
	irr::gui::IGUIButton* btnChainWhenAvail;

	//cancel or finish
	irr::gui::IGUIButton* btnCancelOrFinish;
};

class Game final : public info_panel_elements, public main_menu_panel_elements, public title_auth_panel_elements, public lan_panel_elements, public host_creation_panel_elements,
					public host_panel_elements, public replay_panel_elements, public puzzle_panel_elements, public deck_edit_page_elements,
					public server_lobby_page_elements, public game_field_elements {

public:
	~Game();
	void Initialize();
	bool LoadCore();
#ifdef YGOPRO_BUILD_DLL
	void LoadCoreFromRepos();
#endif
	// FASE 38 — game_data_ready.h. The single predicate every duel-starting
	// button gate now goes through, in place of the bare `coreloaded` reads
	// that used to be scattered across game.cpp/menu_handler.cpp/duelclient.cpp
	// (see game_data_ready.h for why `coreloaded` alone was wrong on both
	// build variants).
	bool IsGameDataReady() const;
	// Refreshes the enabled state (and the explanatory tooltip) of every
	// button gated by IsGameDataReady(). Called once a frame from MainLoop()
	// so a repo that starts or finishes updating after the main menu is
	// already showing — not just the very first load — is reflected without
	// needing a dedicated call site at every place repo state can change.
	void UpdateGameDataReadyGate();
	// FASE 59 — design/blocco-online.md. Recomputes online_gate.h's
	// EvaluateOnlineGate() from current state (ClientUpdater's R1 fact,
	// this object's own R2 fact below) and folds it into the session latch
	// — called once a frame from MainLoop(), same cadence as
	// UpdateGameDataReadyGate() above, so the monotonic "chiuso resta
	// chiuso" rule (§4) sees every state change, not just the ones that
	// happen to coincide with a manifest re-check.
	void RefreshOnlineGate();
	bool OnlineGateClosed() const {
		return online_gate_latch.Current() != ygo::OnlineGateReason::Open;
	}
	ygo::OnlineGateReason GetOnlineGateReason() const {
		return online_gate_latch.Current();
	}
	// The ONE player-facing text for every call site that must honor the
	// gate (design/blocco-online.md §5, FASE 59 point 6): bottone Online,
	// ingresso per IP, ServerLobby::JoinServer, l'uscita a fine partita.
	// Must only be called when OnlineGateClosed() is true.
	std::wstring GetOnlineGateMessage() const;
	// Pops GetOnlineGateMessage() and opens the releases page once per
	// session (design/blocco-online.md §5: "un bottone... mostra l'avviso").
	void ShowOnlineGateWarning();
	bool RestartAllowedNow() const; // FASE 86b
	bool MainLoop();
	bool ApplySkin(const epro::path_string& skin, bool reload = false, bool firstrun = false);
	void RefreshDeck(irr::gui::IGUIComboBox* cbDeck);
	void RefreshLFLists();
	void RefreshAiDecks();
	void RefreshReplay();
	void RefreshSingleplay();
	void DrawSelectionLine(const Materials::QuadVertex vec, bool strip, int width, irr::video::SColor color);
	void DrawBackGround();
	void DrawLinkedZones(ClientCard* pcard);
	void DrawCards();
	void DrawCard(ClientCard* pcard);
	void DrawMisc();
	void DrawStatus(ClientCard* pcard);
	void DrawDuelHud();
	void DrawMatchClock();
	void UpdateHudWindows(bool force = false);
	void PlaceHudWindow(irr::gui::IGUIWindow* w, int& cx, int& cy, const irr::core::recti& def, irr::core::vector2di& last);
	irr::gui::IGUIWindow* wPhaseHud{};
	irr::gui::IGUIWindow* wMatchClock{};
	irr::core::vector2di hudPhaseLast, hudClockLast;
	// Tournament match clock (STOC_MATCH_CLOCK): network thread writes, draw thread reads. deadline is steady-clock ms, -1 = no packet yet.
	std::atomic<int64_t> match_clock_deadline_ms{ -1 };
	std::atomic<uint32_t> match_clock_total{ 0 };
	void DrawPendScale(ClientCard* pcard);
	void DrawStackIndicator(epro::wstringview text, const Materials::QuadVertex v, bool opponent);
	void DrawGUI();
	void DrawSpec();
	void DrawBackImage(irr::video::ITexture* texture, bool resized);
	void ShowElement(irr::gui::IGUIElement* element, int autoframe = 0);
	void HideElement(irr::gui::IGUIElement* element, bool set_action = false);
	void PopupElement(irr::gui::IGUIElement* element, int hideframe = 0);
	void WaitFrameSignal(int frame, std::unique_lock<epro::mutex>& _lck);
	void DrawThumb(const CardDataC* cp, irr::core::vector2di pos, LFList* lflist, bool drag = false, const irr::core::recti* cliprect = nullptr, bool loadimage = true);
	void DrawDeckBd();
	void SaveConfig();
	// FASE 4f, §12: sets btnTitleAuth's label to Login/Logout depending on
	// whether gGameConfig->titleCredential is currently empty. Called once
	// at menu construction and again after every login/logout so the two
	// places (init, menu_handler.cpp's button dispatch) never duplicate
	// the label logic.
	void UpdateTitleAuthButton();
	// FASE 27.2: parte la verifica della chiave appena incollata (worker,
	// non blocca il disegno) e mette la finestra in attesa. Chiamata dal
	// bottone Salva.
	void StartTitleCredentialCheck();
	// FASE 27.2: chiude la verifica con l'esito arrivato dal worker — una
	// frase per ognuno dei cinque casi, e il salvataggio per tutti tranne
	// il 401. Chiamata dal MainLoop, che ritira il risultato.
	void FinishTitleCredentialCheck(const TitleCheckin::CredentialCheckResult& result);
	// La chiave in attesa di verdetto: si scrive in gGameConfig solo se il
	// verdetto non e' "non riconosciuta" (401), quindi fino ad allora sta
	// qui e non nel config.
	std::string pending_title_credential;
	// FASE 88A. Opens the upload window for `tournament` (already validated by
	// deep_link::ParseListLink). Refuses with a message if there is no credential.
	// FASE 98E-2: fedelex://mazzo?id=<id> — download the public deck, save it
	// in deck/, open it in the editor.
	void OpenDeckFromLink(const std::string& id);
	void FinishDeckFromLink(const TitleCheckin::ApiResult& r);
	// Audit 2026-10-31 #40: the downloaded deck is held here until the user confirms.
	void ConfirmDeckFromLink(bool yes);
	std::string deck_link_body;
	std::string deck_link_name;
	std::string deck_link_id; // set while the download is waiting to start or running
	bool deck_link_started = false;
	void OpenDecklistUpload(const std::string& tournament);
	void UpdateDecklistPreview();
	void OnDecklistSend(); // first click asks for confirmation, second sends
	void FinishDecklistUpload(const TitleCheckin::DecklistResult& result);
	std::string decklist_tournament;
	std::string decklist_ydk;
	bool decklist_confirming = false;
	// FASE 98C (player_panel.cpp): profilo, pubblicazioni, mazzi pubblicati e
	// replay cloud, sulle rotte /v1/client/* (contratto in PHASES.md FASE 98).
	void BuildPlayerPanel();
	void PlayerPanelFrame(); // MainLoop: coda delle richieste, risultati, icona
	void OnPlayerPanelButton(int id);
	void OnPubDeckDeckChanged();
	void RequestPlayerProfile();
	void ClearPlayerProfile(); // logout: il nickname torna modificabile
	irr::gui::IGUIWindow* wBtnPlayer;
	irr::gui::IGUIButton* btnPlayerIcon;
	irr::video::ITexture* texPlayerIcon[2]{};
	irr::core::recti PlayerIconRect() const;
	irr::gui::IGUIWindow* wPlayer;
	irr::gui::IGUIStaticText* stPlayerProfile;
	irr::gui::IGUIStaticText* stPlayerSlots;
	irr::gui::IGUIListBox* lstPlayerPubs;
	irr::gui::IGUIButton* btnPubDeckSend;
	irr::gui::IGUIStaticText* stPlayerStatus;
	irr::gui::IGUIWindow* wPubDeck;
	irr::gui::IGUIComboBox* cbPubDeckDeck;
	irr::gui::IGUIListBox* lstPubDeckCards;
	irr::gui::IGUIEditBox* ebPubDeckTitle;
	irr::gui::IGUIEditBox* ebPubDeckDesc;
	irr::gui::IGUIComboBox* cbPubDeckReplay;
	irr::gui::IGUIStaticText* stPubDeckStatus;
	irr::gui::IGUIWindow* wCloud;
	irr::gui::IGUIListBox* lstCloud;
	irr::gui::IGUIComboBox* cbCloudLocal;
	irr::gui::IGUIEditBox* ebCloudTitle;
	irr::gui::IGUIEditBox* ebCloudDesc;
	irr::gui::IGUIStaticText* stCloudStatus;
	struct PlayerApiCall {
		std::string tag, method, path;
		std::string body; // JSON object text, empty for GET/DELETE
	};
	std::deque<PlayerApiCall> player_api_queue;
	struct PlayerPub { bool is_deck; std::string id; bool published; std::string name, description; }; // 98N: name/description dei mazzi precompilano la modifica
	std::vector<PlayerPub> player_pubs; // same order as lstPlayerPubs
	std::vector<std::string> cloud_ids; // same order as lstCloud
	std::vector<bool> cloud_published;
	std::vector<epro::path_string> pubdeck_replay_files, cloud_local_files;
	std::string pubdeck_ydk;
	std::string pubdeck_edit_id; // FASE 98L: non vuoto = la finestra Pubblica modifica questa pubblicazione
	std::string forced_nickname;
	// FASE 122B (player_panel.cpp): mazzi nel cloud
	struct CloudSlot { bool used = false; std::string name, updated_at; };
	CloudSlot cloud_slots[10];
	irr::gui::IGUIWindow* wCloudDecks;
	irr::gui::IGUIListBox* lstCloudDecks;
	irr::gui::IGUIComboBox* cbCloudDeckLocal;
	irr::gui::IGUIButton* btnCloudDeckPut;
	irr::gui::IGUIButton* btnCloudDeckDelete;
	irr::gui::IGUIButton* btnCloudDeckSync;
	irr::gui::IGUICheckBox* chkCloudDeckOnStart;
	irr::gui::IGUIStaticText* stCloudDeckStatus;
	long long cloud_wait_until_ms = 0; // freno 10 s: solo mostrato, lo fa rispettare il server
	int cloud_wait_shown = -1;
	bool cloud_delete_confirming = false;
	void FillCloudDeckList();
	void UpdateCloudDeckButtons();
	void ApplyCloudDecks(const std::string& body, bool manual);
	// Logout con mazzi [Cloud] locali: finestra a stati, un PUT alla volta (player_panel.cpp)
	enum { LOGOUT_NONE, LOGOUT_CHECK, LOGOUT_OFFLINE, LOGOUT_QUESTION, LOGOUT_UPLOAD, LOGOUT_FAILED };
	struct LogoutDeck { std::string stem, name, content, reason; int slot = 0; bool modified = false, failed = false; };
	irr::gui::IGUIWindow* wLogout;
	irr::gui::IGUIStaticText* stLogout;
	irr::gui::IGUIButton* btnLogout[3];
	std::vector<LogoutDeck> logout_decks;
	int logout_state = LOGOUT_NONE;
	size_t logout_pos = 0;
	bool logout_inflight = false;
	long long logout_next_ms = 0;
	int logout_shown = -1;
	void StartLogout();
	void FinishLogout(const std::wstring& nota);
	void LogoutFrame();
	void LogoutShow(int state, const std::wstring& text, const wchar_t* l1, const wchar_t* l2, const wchar_t* l3);
	void LogoutButton(int id);
	int LogoutDeleteFiles(bool keep_failed);
	std::wstring LogoutFailedText();
	bool player_profile_requested = false;
	// FASE 124d (judge_chat.cpp): scheda «Judge Chat» di wInfos. Il bot decide tutto (livello, quota, coda, regole): qui solo UI.
	struct JudgeMsg {
		int kind = 0; // 0 = Tu, 1 = Oracolo, 2 = sistema
		std::string ticket;
		std::wstring text;
		bool not_counted = false, reported = false, bad = false;
	};
	struct JudgeChat {
		std::vector<JudgeMsg> msgs;
		bool snapshot = false;
		std::string snapshot_b64;
		std::wstring head; // fissata al momento dell'istantanea
		std::string root, last_ticket;
		long long first_ms = -1; // created_at del primo messaggio, ms dall'epoca (UTC)
		int messages_left = 3;
		bool closed = false, waiting = false, stick = true, typed = false;
		int cd_stage = 0; // 1 = conto alla rovescia mostrato, 2 = ultimo minuto
		bool has_err = false;
		ygo::JudgeErrorInfo err;
		ygo::JudgeCoachingInfo coaching;
		std::wstring last_question;
	} jc;
	std::string jc_quota_plan;
	int jc_quota_left = 0, jc_quota_total = 0, jc_quota_bonus = 0;
	bool jc_quota_unlimited = false;
	bool jc_quota_asked = false, jc_active = false;
	irr::gui::IGUITab* tabJudge = nullptr;
	irr::gui::IGUIElement* jcView = nullptr;
	irr::gui::IGUIEditBox* ebJudgeQuestion = nullptr;
	irr::gui::IGUIButton *btnJudgeSnap = nullptr, *btnJudgeSend = nullptr, *btnJudgeRetry = nullptr, *btnJudgeAnother = nullptr, *btnJudgeCopy = nullptr, *btnExpandJudge = nullptr;
	std::string player_role;
	std::string judge_ticket; // non vuoto = in attesa di una risposta
	long long judge_next_poll_ms = 0;
	unsigned judge_tick = 0;
	void PopulateJudgeChatTab();
	void JudgeChatFrame(bool available); // una volta a frame, da PlayerPanelFrame
	void OnJudgeChatButton(int id);
	void OnJudgeChatApi(const TitleCheckin::ApiResult& result);
	void OnJudgeReport(size_t msg_index);
	void JudgeMoment(const char* name, float intensity = 0.f); // evento `momento` per il Sound Designer: nessun suono nuovo qui
	bool CollectJudgeReplay(std::string& out);
	void QueuePlayerApi(std::string tag, std::string method, std::string path, std::string body = {});
	void OnPlayerApiResult(const TitleCheckin::ApiResult& result);
	// FASE 131b (segnala_problema.cpp, D-146): finestra «Segnala un problema». Logica pura in segnalazione.h e rilevamento_blocco.h.
	irr::gui::IGUIWindow* wSegnala = nullptr;
	irr::gui::IGUIStaticText *stSegnalaDomanda = nullptr, *stSegnalaCat = nullptr, *stSegnalaAltro = nullptr, *stSegnalaPassi = nullptr, *stSegnalaCorr = nullptr, *stSegnalaElenco = nullptr, *stSegnalaStato = nullptr;
	irr::gui::IGUIComboBox* cbSegnalaCat = nullptr;
	irr::gui::IGUIEditBox *ebSegnalaAltro = nullptr, *ebSegnalaPassi = nullptr, *ebSegnalaCorr = nullptr;
	irr::gui::IGUIButton *btnSegnalaSi = nullptr, *btnSegnalaNo = nullptr, *btnSegnalaNonOra = nullptr, *btnSegnalaSend = nullptr,
		*btnSegnalaNoAtt = nullptr, *btnSegnalaRetry = nullptr, *btnSegnalaClose = nullptr, *btnSegnalaDuel = nullptr, *btnSegnalaTogli[3] = {};
	irr::gui::IGUIStaticText* wSegnalaLato = nullptr;
	irr::gui::IGUIImage* imgSegnala[3] = {};
	irr::video::ITexture* texSegnala[3] = {};
	ygo::RilevamentoBlocco blocco; // solo thread principale: gli altri thread passano da SegnalaEvento()
	std::vector<std::pair<std::string, std::wstring>> segnala_cat; // codice, testo; l'ultima voce del combo e' sempre «Altro»
	bool segnala_cat_ok = false, segnala_cat_fail = false, segnala_corretta = false, segnala_invio = false, segnala_torna_menu = false;
	int segnala_fase = 0; // 0 chiusa, 1 proposta dell'ipotesi, 2 modulo
	int segnala_cat_sel = -2;
	ygo::IpotesiBlocco segnala_ip = ygo::IpotesiBlocco::Nessuna;
	ygo::IpotesiBlocco segnala_ip_attesa = ygo::IpotesiBlocco::Nessuna; // scattata durante una partita: si propone alla fine
	ygo::Segnalazione segnala_dati;
	bool segnala_avvio_notato = false, segnala_upd_noto = false, segnala_upd_fail = false, segnala_upd_ok = false;
	epro::mutex segnala_mutex;
	std::vector<ygo::EventoBlocco> segnala_pending;
	void PopulateSegnalaWindow();
	void SegnalaEvento(ygo::EventoTipo tipo, const std::string& nome, const std::string& esito = {}); // qualunque thread
	void SegnalaFrame(bool logged); // una volta a frame, da PlayerPanelFrame
	void SegnalaApri(ygo::IpotesiBlocco ip);
	void SegnalaChiudi();
	std::string SegnalaNomeSchermata(irr::gui::IGUIElement* win);
	void SegnalaLayout();
	void SegnalaRicostruisciAnteprime();
	bool SegnalaCattura(ygo::IpotesiBlocco ip, long long t_ms);
	void OnSegnalaButton(int id);
	void OnSegnalaApi(const TitleCheckin::ApiResult& result);
	static std::string SegnalaHashHex(const std::wstring& text);
	void RefreshPublications();
	struct RepoGui {
		std::string path;
		IProgressBar* progress1;
		IProgressBar* progress2;
		irr::gui::IGUIButton* history_button1;
		irr::gui::IGUIButton* history_button2;
		std::wstring commit_history_full;
		std::wstring commit_history_partial;
	};
	RepoGui* AddGithubRepositoryStatusWindow(const GitRepo* repo);
	void LoadGithubRepositories();
	void ParseGithubRepositories(const std::vector<const GitRepo*>& repos);
	void UpdateRepoInfo(const GitRepo* repo, RepoGui* grepo);
	void LoadServers();
	void ShowCardInfo(uint32_t code, bool resize = false, imgType type = imgType::ART);
	void RefreshCardInfoTextPositions();
	void ClearCardInfo(int player = 0);
	void AddChatMsg(epro::wstringview msg, int player, int type);
	void AddChatMsg(epro::wstringview name, epro::wstringview msg, int type);
	void AddLog(epro::wstringview msg, int param = 0);
	void ClearChatMsg();
	void AddDebugMsg(epro::stringview msg);
	void ClearTextures();
	void CloseDuelWindow();
	void PopupMessage(epro::wstringview text, epro::wstringview caption = L"");
	void PopupSaveWindow(epro::wstringview caption, epro::wstringview text, epro::wstringview hint);

	uint8_t LocalPlayer(uint8_t player);
	void UpdateDuelParam();
	void UpdateExtraRules(bool set = false);
	int GetMasterRule(uint64_t param, uint32_t forbidden = 0, int* truerule = 0);
	void ResizePhaseButtons();
	void SetPhaseButtons(bool visibility = false);
	void SetMessageWindow();
	void ResizeCardinfoWindow(bool keep_ratio);

	bool HasFocus(irr::gui::EGUI_ELEMENT_TYPE type) const;

	void RefreshUICoreVersion();
	std::wstring GetLocalizedExpectedCore();
	std::wstring GetLocalizedCompatVersion();
	void ReloadCBSortType();
	void ReloadCBCardType();
	void ReloadCBCardType2();
	void ReloadCBLimit();
	void ReloadCBAttribute();
	void ReloadCBRace();
	void ReloadCBFilterRule();
	void ReloadCBDuelRule(irr::gui::IGUIComboBox* cb = nullptr);
	void ReloadCBRule();
	void ReloadCBCurrentSkin();
	void ReloadCBCoreLogOutput();
	void ReloadCBVsync();
	void ReloadElementsStrings();

	void OnResize();
	template<typename T>
	T Scale(T val) const;
	template<typename T, typename T2, typename T3, typename T4>
	irr::core::rect<T> Scale(T x, T2 y, T3 x2, T4 y2) const;
	template<typename T>
	irr::core::rect<T> Scale(const irr::core::rect<T>& rect) const;
	template<typename T>
	irr::core::vector2d<T> Scale(const irr::core::vector2d<T>& vec) const;
	template<typename T>
	T ResizeX(T x) const;
	template<typename T>
	T ResizeY(T y) const;
	template<typename T, typename T2>
	irr::core::vector2d<T> Scale(T x, T2 y) const;
	irr::core::recti Resize(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2) const;
	irr::core::recti Resize(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, irr::s32 dx, irr::s32 dy, irr::s32 dx2, irr::s32 dy2) const;
	irr::core::vector2d<irr::s32> Resize(irr::s32 x, irr::s32 y, bool reverse = false) const;
	irr::core::recti ResizeWithCappedWidth(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, float targetAspectRatio, bool scale = true) const;
	irr::core::recti ResizeElem(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, bool scale = true) const;
	irr::core::recti ResizePhaseHint(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, irr::s32 width) const;
	irr::core::recti ResizeWinFromCenter(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, irr::s32 xoff = 0, irr::s32 yoff = 0) const;
	irr::core::recti ResizeWin(irr::s32 x, irr::s32 y, irr::s32 x2, irr::s32 y2, bool chat = false) const;
	void SetCentered(irr::gui::IGUIElement* elem, bool use_offset = true) const;
	void ValidateName(irr::gui::IGUIElement* box);

	OCG_Duel SetupDuel(OCG_DuelOptions opts);
	epro::path_string FindScript(epro::path_stringview script_name, irr::io::IReadFile** retarchive = nullptr);
	std::vector<char> FindAndReadScript(epro::stringview script_name);
	std::vector<char> ReadScript(epro::path_stringview script_name, irr::io::IReadFile* archive = nullptr);
	bool LoadScript(OCG_Duel pduel, epro::stringview script_name);
	static int ScriptReader(void* payload, OCG_Duel duel, const char* name);
	static void MessageHandler(void* payload, const char* string, int type);
	static void UpdateDownloadBar(int percentage, int cur, int tot, const char* filename, bool is_new, void* payload);
	static void UpdateUnzipBar(unzip_payload* payload);

	epro::mutex gMutex;
	Signal frameSignal;
	Signal actionSignal;
	Signal replaySignal;
	std::atomic<bool> closeDuelWindow{ false };
	Signal closeDoneSignal;
	DuelInfo dInfo;
	DiscordWrapper discord{};
	ImageManager imageManager;
#ifdef YGOPRO_BUILD_DLL
	void* ocgcore;
	bool coreJustLoaded;
#endif
	bool coreloaded;
	std::wstring corename;
	// FASE 59 — design/blocco-online.md §2, R2. True once
	// LoadCoreFromRepos() has actually swapped in a core that a repository
	// declared (has_core) and successfully synced — i.e. the core in use
	// IS the repository's, the opposite of every one of D240's three
	// mismatch cases. Always false on a static-core build (never set there:
	// LoadCoreFromRepos() doesn't exist in that #ifdef branch), which is
	// exactly the input online_gate.h's EvaluateOnlineGate() needs to treat
	// R2 as always-false on Windows until FASE 60.
	bool core_loaded_from_repo = false;
	ygo::OnlineGateLatch online_gate_latch;
	// FASE 59 — design/blocco-online.md §7: last time
	// ClientUpdater::CheckOnlineGateThreshold() was fired, on a monotonic
	// clock (never wall-clock time, which can be moved backwards/forwards —
	// same reasoning as the grace clock below). steady_clock::time_point{}
	// (epoch) as "never yet" means the very first MainLoop() iteration
	// always fires the first check immediately, which is correct: a manifest
	// re-check costs nothing extra at that point (CheckUpdates() already
	// fires a full check at startup) and there is no reason to wait 15
	// minutes before the FIRST periodic one.
	std::chrono::steady_clock::time_point last_online_gate_check{};
	// FASE 59 — design/blocco-online.md §6. Set the moment RefreshOnlineGate()
	// observes the gate transition from open to closed; std::nullopt means
	// "not currently in a graced closure" (gate open, or closed from before
	// any room was ever joined this session — grace only ever starts
	// relative to a room, see RefreshOnlineGate()'s use of it).
	std::optional<std::chrono::steady_clock::time_point> gate_closed_since;
	ygo::GraceWarningLatch grace_warning_latch;
	bool restart = false;
	// FASE 133: era locale a MainLoop. Il logout lo alza, perche' apre lui la
	// finestra della chiave: il prompt automatico non deve aprirla una seconda volta.
	bool title_auth_prompted = false;
	// Android: closeDevice() only asks the activity to finish; on some phones (MIUI) run() never returns false.
	bool quit_requested = false;
	std::list<FadingUnit> fadingList;
	std::vector<int> logParam;
	std::wstring chatMsg[8];
	std::map<std::string, RepoGui> repoInfoGui;

	uint32_t delta_time;
	uint32_t delta_frames;
	int hideChatTimer;
	bool hideChat;
	float chatTiming[8];
	int chatType[8];
	uint16_t linePatternD3D;
	uint16_t linePatternGL;
	float waitFrame;
	uint32_t signalFrame;
	bool saveReplay;
	int showcard;
	uint32_t showcardcode;
	float showcarddif;
	float showcardp;
	bool is_attacking;
	float attack_sv;
	irr::core::vector3df atk_r;
	irr::core::vector3df atk_t;
	float atkdy;
	int lpframe;
	float lpd;
	int lpplayer;
	int lpccolor;
	int lpcalpha;
	std::wstring lpcstring;
	bool always_chain;
	bool ignore_chain;
	bool chain_when_avail;

	bool is_building;
	bool is_siding;
	uint32_t forbiddentypes;
	uint16_t extra_rules;
	uint64_t duel_param;
	uint32_t showingcard;
	bool cardimagetextureloading;
	float dpi_scale;


	irr::core::dimension2d<irr::u32> window_size;
	irr::core::vector2d<irr::f32> window_scale;

	CGUISkinSystem* skinSystem;

	ClientField dField;
	DeckBuilder deckBuilder;
	MenuHandler menuHandler;
	std::shared_ptr<irr::IrrlichtDevice> device;
	irr::video::IVideoDriver* driver;
	irr::scene::ISceneManager* smgr;
	irr::scene::ICameraSceneNode* camera;
	irr::io::IFileSystem* filesystem;
	void PopulateResourcesDirectories();
	std::vector<epro::path_string> field_dirs;
	std::vector<epro::path_string> pic_dirs;
	std::vector<epro::path_string> cover_dirs;
	std::vector<epro::path_string> script_dirs;
	std::vector<epro::path_string> init_scripts;
	std::vector<epro::path_string> cores_to_load;
	void PopulateLocales();
	void ApplyLocale(size_t index, bool forced = false);
	using locale_entry_t = std::pair<epro::path_string, std::vector<epro::path_string>>;
	std::vector<locale_entry_t> locales;
	epro::mutex popupCheck;
	std::wstring queued_msg;
	std::wstring queued_caption;
	bool should_reload_skin;
	bool should_refresh_hands;
	bool current_topdown;
	bool current_keep_aspect_ratio;
	bool needs_to_acknowledge_discord_host{ false };
	//GUI
	irr::gui::IGUIEnvironment* env;
	irr::gui::CGUITTFont* guiFont;
	irr::gui::CGUITTFont* textFont;
	irr::gui::CGUITTFont* numFont;
	irr::gui::CGUITTFont* adFont;
	irr::gui::CGUITTFont* lpcFont;
	std::map<irr::gui::CGUIImageButton*, uint32_t> imageLoading;
	//hint text
	irr::gui::IGUIStaticText* stHintMsg;
	irr::gui::IGUIStaticText* stTip;
	irr::gui::IGUIStaticText* stCardListTip;

	void PopulateGameHostWindows();
	void PopulateAIBotWindow();
	void PopulateTabSettingsWindow();
	void PopulateSettingsWindow();
	SettingsWindow gSettings;
	irr::gui::IGUIWindow* wBtnSettings;
	irr::gui::CGUIImageButton* btnSettings;

	irr::gui::IGUIWindow* updateWindow;
	irr::gui::IGUIStaticText* updateProgressText;
	IProgressBar* updateProgressTop;
	irr::gui::IGUIStaticText* updateSubprogressText;
	IProgressBar* updateProgressBottom;
	struct ProgressBarStatus {
		bool newFile;
		std::wstring progressText;
		std::wstring subProgressText;
		irr::s32 progressTop;
		irr::s32 progressBottom;
	};

	epro::mutex progressStatusLock;
	ProgressBarStatus progressStatus;

#define sizeofarr(arr) (sizeof(arr)/sizeof(decltype(*arr)))

	//file save
	irr::gui::IGUIWindow* wFileSave;
	irr::gui::IGUIStaticText* stFileSaveHint;
	irr::gui::IGUIEditBox* ebFileSaveName;
	irr::gui::IGUIButton* btnFileSaveYes;
	irr::gui::IGUIButton* btnFileSaveNo;

	irr::gui::IGUIStaticText* fpsCounter;
	std::vector<std::pair<irr::gui::IGUIElement*, uint32_t>> defaultStrings;
};

extern Game* mainGame;

template<typename T>
inline irr::core::vector2d<T> Game::Scale(const irr::core::vector2d<T>& vec) const {
	return Scale<T>(vec.X, vec.Y);
}
template<typename T>
inline T Game::ResizeX(T x) const {
	return Scale<T>(x * window_scale.X);
}
template<typename T>
inline T Game::ResizeY(T y) const {
	return Scale<T>(y * window_scale.Y);
}
template<typename T, typename T2>
inline irr::core::vector2d<T> Game::Scale(T x, T2 y) const {
	return { Scale<T>(x), Scale<T>(y) };
}
template<typename T>
inline T Game::Scale(T val) const {
	return T(val * dpi_scale);
}
template<typename T, typename T2, typename T3, typename T4>
inline irr::core::rect<T> Game::Scale(T x, T2 y, T3 x2, T4 y2) const {
	const auto& scale = dpi_scale;
	return { (T)std::roundf(x * scale),(T)std::roundf(y * scale), (T)std::roundf(x2 * scale), (T)std::roundf(y2 * scale) };
}
template<typename T>
inline irr::core::rect<T> Game::Scale(const irr::core::rect<T>& rect) const {
	return Scale(rect.UpperLeftCorner.X, rect.UpperLeftCorner.Y, rect.LowerRightCorner.X, rect.LowerRightCorner.Y);
}

}

#define UEVENT_EXIT			0x1
#define UEVENT_TOWINDOW		0x2

#define COMMAND_ACTIVATE	0x0001
#define COMMAND_SUMMON		0x0002
#define COMMAND_SPSUMMON	0x0004
#define COMMAND_MSET		0x0008
#define COMMAND_SSET		0x0010
#define COMMAND_REPOS		0x0020
#define COMMAND_ATTACK		0x0040
#define COMMAND_LIST		0x0080
#define COMMAND_OPERATION	0x0100
#define COMMAND_RESET		0x0200

#define POSITION_HINT		0x8000

#define DECK_SEARCH_SCROLL_STEP		100

constexpr float FIELD_X = 4.2f;
constexpr float FIELD_Y = 8.0f;
constexpr float FIELD_Z = 7.8f;
constexpr float FIELD_ANGLE = 0.798055715f; //(std::atan(FIELD_Y / FIELD_Z))

constexpr float CAMERA_LEFT = -0.90f;
constexpr float CAMERA_RIGHT = 0.45f;
constexpr float CAMERA_BOTTOM = -0.42f;
constexpr float CAMERA_TOP = 0.42f;

#endif // GAME_H
