#include "game/Game.h"
namespace fh {
class GameImpl {};
Game::Game(const std::string&, const GameOptions&) {}
Game::~Game() = default;
int Game::Run() { return 0; }
}
