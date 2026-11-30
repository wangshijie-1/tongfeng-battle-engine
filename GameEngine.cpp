#include <chrono>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include "GameEngine.h"
#include "Font.h"   // 暂停/结算文字绘制

GameEngine::GameEngine() :
    scr(Screen::get_screen()),
    lastTick(std::chrono::steady_clock::now()),
    menuMode(scr, false),
    twoPlayerMode(scr),
    pauseCache(),
    tickInterval(GameSpec::GAME_SPEED / GameSpec::getStartSpeed())
{
    if (scr)
    {
        screenW = scr->getWidth();
        screenH = scr->getHeight();
    }
    // SingleMode 引用，配置变更清存档
    menuMode.setSingleMode(&singleMode);
    menuMode.setSaveDataExists(singleMode.hasValidSave());
    enterMenu();
}

GameEngine::~GameEngine()
{
}

void GameEngine::run()
{
    while (!gameOver)
    {
        processInput();        // 高频轮询输入并分发
        updateCurrentMode();   // 按节拍驱动当前模式

        usleep(10000);         // 10ms 让出 CPU
    }
}

// 按键按状态分发
void GameEngine::processInput()
{
    const auto& keys = keyInput.pollKeys();

    for (Function key : keys)
    {
        if (key == Function::None) continue;

        switch (currentState)
        {
        case GameState::MENU:
            handleInput_Menu(key);
            break;
        case GameState::SINGLE_PLAYER:
            handleInput_SinglePlayer(key);
            break;
        case GameState::TWO_PLAYER:
            handleInput_TwoPlayer(key);
            break;
        case GameState::PAUSED:
            handleInput_Paused(key);
            break;
        case GameState::GAME_OVER:
            handleInput_GameOver(key);
            break;
        }
    }

    keyInput.clearQueue();
}

// === 菜单状态按键处理 ===
void GameEngine::handleInput_Menu(Function key)
{
    MenuItem action = menuMode.handleInput(key);

    if (action != MenuItem::COUNT)
    {
        switch (action)
        {
        case MenuItem::SINGLE_PLAYER:
            onMenuSelect_SinglePlayer();
            break;
        case MenuItem::TWO_PLAYER:
            onMenuSelect_TwoPlayer();
            break;
        case MenuItem::CONTINUE_GAME:
            onMenuSelect_ContinueGame();
            break;
        case MenuItem::CONFIG:
            onMenuSelect_Config();
            break;
        default:
            break;
        }
    }
    else
    {
        // 菜单导航/其它按键，仅在此重绘菜单
        // 静止时不重绘
        menuMode.render();
    }
}

// === 单人游戏按键处理 ===
void GameEngine::handleInput_SinglePlayer(Function key)
{
    switch (key)
    {
    case Function::Pause:
    case Function::MENU:
        // 暂停键 或 菜单键 -> 进入暂停/菜单
        if (key == Function::Pause)
        {
            enterPause();
        }
        else  // MENU 键
        {
            // 保存当前对局，回主菜单
            saveCurrentGame();
            prevGameState = currentState;
            enterMenu();
        }
        break;

    case Function::Quit:
        gameOver = true;
        break;

    case Function::Restart:
    case Function::Boost1:
        // R 键（产生 Boost1）：切换蛇速度（档位循环），立即刷新节拍间隔
        singleMode.boostSpeed();
        refreshTick(false);
        break;

    default:
        // 方向键等交给模式处理
        singleMode.handleInput(key);
        break;
    }
}

// === 双人游戏按键处理（预留）===
void GameEngine::handleInput_TwoPlayer(Function key)
{
    switch (key)
    {
    case Function::Pause:
    case Function::MENU:
        if (key == Function::Pause)
        {
            enterPause();
        }
        else
        {
            saveCurrentGame();
            prevGameState = currentState;
            twoPlayerMode.stop();   // 停止双人蛇线程（本分支不走 enterMenu）
            currentState = GameState::MENU;
            menuMode.setSaveDataExists(false);  // 双人模式暂不支持存档
            menuMode.render();
        }
        break;
    case Function::Quit:
        gameOver = true;
        break;
    default:
        twoPlayerMode.handleInput(key);
        break;
    }
}

// === 暂停状态按键处理 ===
void GameEngine::handleInput_Paused(Function key)
{
    switch (key)
    {
    case Function::Pause:
    case Function::Resume:
        // 恢复游戏
        exitPause();
        break;
    case Function::MENU:
        // 保存并回主菜单
        saveCurrentGame();
        exitPause();  // 先还原画面
        enterMenu();
        break;
    case Function::Quit:
        gameOver = true;
        break;
    default:
        break;
    }
}

// === 游戏结束按键处理 ===
void GameEngine::handleInput_GameOver(Function key)
{
    switch (key)
    {
    case Function::MENU:
    case Function::Confirm:
    case Function::Resume:
        // 回主菜单
        enterMenu();
        break;
    case Function::Quit:
        gameOver = true;
        break;
    default:
        break;
    }
}

// 节拍到达时更新
void GameEngine::updateCurrentMode()
{
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick).count();

    if (elapsed < tickInterval)
        return;

    lastTick = now;

    switch (currentState)
    {
    case GameState::SINGLE_PLAYER:
        singleMode.update();
        singleMode.render();
        if (singleMode.isGameOver())
        {
            // 绘制结算画面
            currentState = GameState::GAME_OVER;
            drawGameOver();
        }
        else
        {
            refreshTick(false);
        }
        break;

    case GameState::TWO_PLAYER:
        twoPlayerMode.update();
        twoPlayerMode.render();
        if (twoPlayerMode.isGameOver())
        {
            // 结算画面已由双人模式绘制
            currentState = GameState::GAME_OVER;
        }
        break;

    case GameState::MENU:
        // 菜单静态，进入/按键时绘制一次
        break;

    case GameState::PAUSED:
        // 暂停状态不更新游戏逻辑，暂停遮罩已在 enterPause 绘制
        break;

    case GameState::GAME_OVER:
        break;
    }
}

// === 菜单动作实现 ===
void GameEngine::enterMenu()
{
    twoPlayerMode.stop();   // 停止双人线程
    currentState = GameState::MENU;
    menuMode.setSaveDataExists(singleMode.hasValidSave());
    menuMode.render();   // 进入菜单时绘制一次（菜单为静态画面，无需逐帧重绘）
}

// 重算节拍间隔
void GameEngine::refreshTick(bool useStartSpeed)
{
    const int speed = useStartSpeed ? GameSpec::getStartSpeed() : singleMode.getSnakeSpeed();
    tickInterval = GameSpec::GAME_SPEED / speed;
}

void GameEngine::onMenuSelect_SinglePlayer()
{
    twoPlayerMode.stop();   // 若此前在双人模式，确保其蛇线程已停止
    // 新开一局
    singleMode.resetGame();
    currentState = GameState::SINGLE_PLAYER;
    refreshTick(true);
    lastTick = std::chrono::steady_clock::now();
    singleMode.render_full();   // 首帧整屏渲染
}

void GameEngine::onMenuSelect_TwoPlayer()
{
    twoPlayerMode.resetGame();   // 重新开局
    currentState = GameState::TWO_PLAYER;
    // 双人模式节拍 10ms
    // 蛇速由各自线程计时决定
    tickInterval = 10;
    lastTick = std::chrono::steady_clock::now();
    twoPlayerMode.render_full();   // 首帧整屏渲染
}

void GameEngine::onMenuSelect_ContinueGame()
{
    // 读档
    if (loadSavedGame())
    {
        currentState = GameState::SINGLE_PLAYER;
        refreshTick(false);
        lastTick = std::chrono::steady_clock::now();
        singleMode.render_full();   // 首帧整屏渲染
    }
}

void GameEngine::onMenuSelect_Config()
{
    // 格子大小变更，重建 Board
    bool cellSizeChanged = (currentState == GameState::SINGLE_PLAYER ||
                            currentState == GameState::PAUSED);
    if (cellSizeChanged)
        singleMode.recalcBoard();
    // 速度按起步档重算
    if (currentState == GameState::SINGLE_PLAYER)
        refreshTick(true);
    // 回菜单
    enterMenu();
}

void GameEngine::drawGameOver()
{
    if (!scr) return;
    scr->clear(0x000000);

    const int scale = 3;
    const char* title = singleMode.isWin() ? "胜利" : "游戏结束";
    int titleColor = singleMode.isWin() ? 0x40FF40 : 0xFF4040;
    int w = Font::textWidth(title, scale);
    Font::drawText(scr, (screenW - w) / 2, screenH / 2 - 40, title, titleColor, scale);

    // 提示文字使用英文
    char score[32];
    snprintf(score, sizeof(score), "SCORE: %d", singleMode.getScore());
    int sw = Font::textWidth(score, 2);
    Font::drawText(scr, (screenW - sw) / 2, screenH / 2 + 20, score, 0xFFFFFF, 2);

    // 提示返回菜单
    const char* hint = "PRESS MENU";
    int hw = Font::textWidth(hint, 2);
    Font::drawText(scr, (screenW - hw) / 2, screenH / 2 + 60, hint, 0xAAAAAA, 2);
}

// === 存档管理 ===
void GameEngine::saveCurrentGame()
{
    if (currentState == GameState::SINGLE_PLAYER || currentState == GameState::PAUSED)
    {
        singleMode.saveState();
        menuMode.setSaveDataExists(true);
    }
}

bool GameEngine::loadSavedGame()
{
    if (singleMode.hasValidSave())
    {
        singleMode.loadState();
        return true;
    }
    return false;
}

// 暂停，缓存被覆盖区域像素
void GameEngine::enterPause()
{
    if (currentState != GameState::SINGLE_PLAYER && currentState != GameState::TWO_PLAYER)
        return;

    prevGameState = currentState;
    currentState = GameState::PAUSED;

    // 双人蛇由线程驱动，暂停时冻结线程
    if (prevGameState == GameState::TWO_PLAYER)
        twoPlayerMode.setPaused(true);

    // 缓存区域像素
    cachePauseArea();

    // 绘制半透明遮罩
    drawPauseOverlay();
}

void GameEngine::exitPause()
{
    if (currentState != GameState::PAUSED)
        return;

    // 写回缓存像素
    restorePauseArea();

    // 恢复状态
    currentState = prevGameState;
    lastTick = std::chrono::steady_clock::now();  // 重置节拍

    // 恢复线程

    if (prevGameState == GameState::TWO_PLAYER)
        twoPlayerMode.setPaused(false);
}

void GameEngine::cachePauseArea()
{
    if (!scr) return;

    // 屏幕中心区域
    int overlayW = screenW / 2;
    int overlayH = screenH / 3;
    int overlayX = (screenW - overlayW) / 2;
    int overlayY = (screenH - overlayH) / 2;

    pauseCache.x = overlayX;
    pauseCache.y = overlayY;
    pauseCache.w = overlayW;
    pauseCache.h = overlayH;

    pauseCache.pixels.resize(overlayW * overlayH);

    int* fb = scr->getFrameBuffer();

    // 从帧缓冲区读取像素
    for (int y = 0; y < overlayH; ++y)
    {
        for (int x = 0; x < overlayW; ++x)
        {
            int srcX = overlayX + x;
            int srcY = overlayY + y;
            if (srcX >= 0 && srcX < screenW && srcY >= 0 && srcY < screenH)
            {
                pauseCache.pixels[y * overlayW + x] = fb[srcY * screenW + srcX];
            }
        }
    }
    pauseCache.valid = true;
}

void GameEngine::restorePauseArea()
{
    if (!scr || !pauseCache.valid) return;

    int overlayW = pauseCache.w;
    int overlayH = pauseCache.h;
    int overlayX = pauseCache.x;
    int overlayY = pauseCache.y;

    int* fb = scr->getFrameBuffer();

    // 直接写回缓存像素
    for (int y = 0; y < overlayH; ++y)
    {
        for (int x = 0; x < overlayW; ++x)
        {
            int dstX = overlayX + x;
            int dstY = overlayY + y;
            if (dstX >= 0 && dstX < screenW && dstY >= 0 && dstY < screenH)
            {
                fb[dstY * screenW + dstX] = pauseCache.pixels[y * overlayW + x];
            }
        }
    }

    pauseCache.valid = false;  // 清除缓存标记
}

void GameEngine::drawPauseOverlay()
{
    if (!scr) return;

    int overlayW = screenW / 2;
    int overlayH = screenH / 3;
    int overlayX = (screenW - overlayW) / 2;
    int overlayY = (screenH - overlayH) / 2;

    // 遮罩和提示框的颜色
    const int overlayColor = 0x000000;  // 遮罩底色（深色）
    const int hintColor   = 0xFFFF00;   // 提示框（脉冲黄）

    // 按 alpha 混合，恢复时写回缓存像素

    int* fb = scr->getFrameBuffer();
    const int alpha = 160;  // 0~255，越大越不透明
    for (int y = 0; y < overlayH; ++y)
    {
        for (int x = 0; x < overlayW; ++x)
        {
            int dstX = overlayX + x;
            int dstY = overlayY + y;
            if (dstX < 0 || dstX >= screenW || dstY < 0 || dstY >= screenH)
                continue;

            int base = fb[dstY * screenW + dstX];
            // RGB 三通道分别混合
            int br = (base & 0xFF);
            int bg = (base >> 8) & 0xFF;
            int bb = (base >> 16) & 0xFF;
            int or_ = (overlayColor & 0xFF);
            int og = (overlayColor >> 8) & 0xFF;
            int ob = (overlayColor >> 16) & 0xFF;
            int r = (br * (255 - alpha) + or_ * alpha) / 255;
            int g = (bg * (255 - alpha) + og * alpha) / 255;
            int b = (bb * (255 - alpha) + ob * alpha) / 255;
            fb[dstY * screenW + dstX] = (r) | (g << 8) | (b << 16);
        }
    }

    // 绘制暂停提示框
    int boxW = overlayW - 40;
    int boxH = 60;
    int boxX = overlayX + 20;
    int boxY = overlayY + (overlayH - boxH) / 2;
    scr->draw_retangle(boxX, boxY, boxW, boxH, hintColor);

    // 提示字
    const int txtScale = 2;
    const char* cn = "暂停";
    const char* en = "PAUSE";
    int cnW = Font::textWidth(cn, txtScale);
    Font::drawText(scr, overlayX + (overlayW - cnW) / 2, boxY + 6, cn, 0x000000, txtScale);
    int enW = Font::textWidth(en, 1);
    Font::drawText(scr, overlayX + (overlayW - enW) / 2, boxY + 32, en, 0x000000, 1);

    // 分数使用英文
    char score[24];
    snprintf(score, sizeof(score), "SCORE:%d", singleMode.getScore());
    int scW = Font::textWidth(score, 1);
    Font::drawText(scr, overlayX + (overlayW - scW) / 2, boxY + boxH + 8, score, 0xFFFF00, 1);
}