#pragma once

#include <windows.h>
#include <initializer_list>
#include <string>
#include <vector>

struct IRenderPipelineNative;
namespace player_ui {
void Initialize(HWND window, IRenderPipelineNative& pipeline);
void Shutdown();
void Render();
bool HandleMessage(const MSG& message);
bool CapturesInput();
bool ShowFront(bool newGame);
bool ShowOptions(bool inFlight);
bool ShowDialogue(const char* speaker, const char* line,
                  std::initializer_list<const char*> choices, void (*select)(unsigned));
void SetWalkInteractionHint(const char* npc);
void SetSkateHud(const char* score);
bool ShowBowlingSetup(const char* title, const char* detail,
                      std::initializer_list<const char*> choices, void (*select)(unsigned));
struct BowlingFrameView
{
    std::string deliveries;
    int running = -1;
};
bool ShowBowlingScorecard(const char* title, const char* detail,
                          const std::vector<BowlingFrameView>& frames);
void SetBowlingHud(const char* label, const char* detail, void (*showScorecard)());
void CloseBowlingMenus();
bool ShowApartmentConsole(const char* title, const char* detail,
                          std::initializer_list<const char*> choices, void (*select)(unsigned));
bool ShowApartmentChoices(const char* title, const char* detail,
                          const std::vector<std::string>& choices, void (*select)(unsigned));
bool ShowScrollableApartmentChoices(const char* title, const char* detail,
                                    const std::vector<std::string>& choices, void (*select)(unsigned));
void CloseApartmentConsole();
bool BowlingButtonAt(int x, int y);
bool DialogueIsOpen();
bool ShowDialogueChoices(const char* title, const char* line, const std::vector<std::string>& choices,
                         void (*select)(unsigned));
struct TournamentScoreRow
{
    std::string Name;
    int Frags, Deaths;
    bool Local;
};

struct TournamentHudView
{
    std::string Score, Weapon, Feed, Center;
    int Health = 0, Cells = 0, Capacity = 0, Charge = 0, DamageSector = 0;
    bool Reloading = false, Protected = false, Reticle = false, Hit = false, Frag = false, Hurt = false;
};

bool ShowTournamentSetup(const char* title, const char* detail,
                         const std::vector<std::string>& choices, void (*select)(unsigned));
bool ShowTournamentScoreboard(const char* title, const char* detail,
                              const std::vector<TournamentScoreRow>& rows,
                              std::initializer_list<const char*> choices, void (*select)(unsigned));
void SetTournamentHud(const TournamentHudView* state);
void CloseDialogue();
int TakeFrontAction();
void CloseFront();
void Reload();
void SetUiScale(float value);
void SetPointerScale(float value);
}
