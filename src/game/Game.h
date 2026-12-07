#pragma once
#include <memory>
#include <string>

namespace fh {

struct GameOptions {
    int width = 1600, height = 900;
    std::string scenario;          // empty: choose in the menu
    std::string screenshotPath;   // render a few frames, save a screenshot and quit
    std::string autoCountry;      // skip the main menu and play this tag
    std::string openPanel;        // open a UI panel at start (for screenshots)
    int exitAfterFrames = 0;
    int skipDays = 0;             // fast-forward the simulation before showing
    float camX = -1, camY = -1, camZoom = -1;
};

class GameImpl;

class Game {
public:
    Game(const std::string& dataDir, const GameOptions& opt);
    ~Game();
    int Run();

private:
    std::unique_ptr<GameImpl> impl_;
};

}  // namespace fh
