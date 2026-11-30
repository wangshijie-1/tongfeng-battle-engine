#ifndef TWO_PLAYER_MODE_H
#define TWO_PLAYER_MODE_H

#include "Snake.h"
#include "board.h"
#include "food.h"
#include "render.h"
#include "Screen.h"
#include "World_Unit.h"
#include "KeyInput.h"
#include <mutex>
#include <thread>
#include <atomic>
#include <chrono>
#include <vector>      // 准备阶段提示文字的像素缓存

// 双人，两蛇各一线程，独立计时
// 渲染由引擎每 10ms 执行，不在蛇线程
//
// 以下照抄单人：
//   - Snake::move() 未改动
//   - 撞墙、自撞照抄单人
//   - 生成食物照抄单人
// 双人新增：
//   - 撞对方身子 / 头碰头
//   - 各自加速，互不影响
//   - 死亡判定在移动后
class TwoPlayerMode
{
public:
    TwoPlayerMode(Screen* s = nullptr);
    ~TwoPlayerMode();

    // 接收引擎分发的按键，改变对应蛇方向/加速
    void handleInput(Function key);

    // 逻辑更新：移动由各蛇线程完成，这里为空（兼容引擎节拍）
    void update();

    // 渲染：首帧完整清屏一次；之后每帧只重绘“发生变化”的蛇头/尾与食物（监视变化）
    void render_full();
    void render();

    // 是否游戏结束（一方/双方死亡）
    bool isGameOver() const { return gameOver.load(); }

    // 获胜方：0=平局，1=P1，2=P2
    int getWinner() const { return winner.load(); }

    // 重置为新对局，停线程，重建棋盘与蛇，重启线程
    void resetGame();

    // 停止蛇线程（离开双人模式时由引擎调用）
    void stop();

    // 暂停/恢复蛇线程，暂停时线程冻结
    void setPaused(bool p) { paused.store(p); }

private:
    void initGame();
    void spawnFood();                                       // 照抄单人食物生成
    bool checkCollision(Snake* self, Snake* other);         // 撞墙/自撞照抄 + 撞对方身
    void finalize();                                        // 结算 winner / gameOver
    void snakeThread(Snake* self, Snake* other,
                     std::atomic<bool>* selfDead,
                     std::atomic<bool>* otherDead);          // 单条蛇的移动线程
    void stopThreads();

    // 草地渲染，照抄单人增量渲染
    // 每帧无条件擦旧尾+画头+画头后一节，各蛇用专属颜色。
    void drawSnakeMature(Snake* self, int headColor, int bodyColor);
    // 右侧栏：只更新两条蛇长度数字（背景/标签由 render_full 初始化）
    void drawSideNumbers();

    Screen* screen = nullptr;

    Board board;
    Snake snake1;
    Snake snake2;
    Food food;
    ScreenRender renderer;

    std::mutex mtx;                  // 保护两蛇 body / food / board 标记 / 结算状态
    std::thread thread1, thread2;
    std::atomic<bool> running{false};
    std::atomic<bool> paused{false};   // 暂停时冻结蛇移动线程（不退出、不累计不移动）
    std::atomic<bool> started{false};   // 准备阶段：进入后蛇不动，任一方按方向键才开始
    std::atomic<bool> dead1{false};
    std::atomic<bool> dead2{false};
    std::atomic<bool> gameOver{false};
    std::atomic<int>  winner{0};

    static const int FRAME_MS = 10;   // 草地监视/线程累计刷新间隔(ms)；类外有定义

    // 记录上一帧食物位置，擦除残留像素
    Position lastFoodPos{ -1, -1 };

    // 准备阶段提示文字：进入时记录覆盖区域的原始像素，开始后一次性还原（不每帧重绘）
    void showStartHint();
    void clearStartHint();
    bool hintActive{false};
    int hintX{0}, hintY{0}, hintW{0}, hintH{0};
    std::vector<int> hintBuf;
};

#endif
