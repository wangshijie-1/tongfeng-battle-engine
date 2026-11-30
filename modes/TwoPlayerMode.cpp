#include "TwoPlayerMode.h"
#include "World_Unit.h"
#include "Font.h"
#include <cstdio>
#include <cstring>     // memcpy：准备阶段提示文字的像素记录/还原

TwoPlayerMode::TwoPlayerMode(Screen* s) :
    screen(s ? s : Screen::get_screen()),
    board(),
    food(Position{ 1,1 }, GameSpec::getCellSize(), Color[FOOD])
{
    initGame();
}

TwoPlayerMode::~TwoPlayerMode()
{
    stopThreads();
}

// ===================== 初始化 =====================
void TwoPlayerMode::initGame()
{
    int screenH = screen ? screen->getHeight() : GameSpec::SCREEN_H_DEFAULT;
    int screenW = screen ? screen->getWidth()  : GameSpec::BOARD_RENDER_W;
    board = Board(GameSpec::getGridW(screenW), GameSpec::getGridH(screenH));

    // 建墙（照抄单人）
    for (int i = 0; i < board.getWidth(); i++)
    {
        board.setCellType({ i, 0 }, CellType::WALL);
        board.setCellType({ i, board.getHeight() - 1 }, CellType::WALL);
    }
    for (int i = 0; i < board.getHeight(); i++)
    {
        board.setCellType({ 0, i }, CellType::WALL);
        board.setCellType({ board.getWidth() - 1, i }, CellType::WALL);
    }

    int w = board.getWidth();
    int h = board.getHeight();

    // 两条蛇对角出生，保持与墙的距离（出生不会撞墙）
    Position head1 = { w / 4,     h - 3 };   // P1(WASD)：左下，朝右
    Position head2 = { 3 * w / 4, 2 };        // P2(方向键)：右上，朝左

    // 颜色区分：P1 火山红头 + 全息青身；P2 阳光黄头 + 橙黄身
    snake1.setColors(0xFF0000, 0x00D4AA);
    snake2.setColors(0xFFC400, 0xFF8000);

    snake1.initAt(head1, Direction::RIGHT, 3);
    snake2.initAt(head2, Direction::LEFT,  3);

    dead1.store(false);
    dead2.store(false);
    gameOver.store(false);
    winner.store(0);
    started.store(false);   // 准备阶段：等任一方按方向键才开始
    hintActive = false;      // 准备阶段提示：下一帧重新记录原像素并绘制

    // 食物（照抄单人）
    food.setExist(false);
    spawnFood();

    // 标记蛇身到 Board
    // 使用 body 真实坐标

    for (const auto& p : snake1.getBody()) board.setCellType(p, CellType::SNAKE_BODY);
    board.setCellType(snake1.getBody().front(), CellType::SNAKE_HEAD);
    for (const auto& p : snake2.getBody()) board.setCellType(p, CellType::SNAKE_BODY);
    board.setCellType(snake2.getBody().front(), CellType::SNAKE_HEAD);
    if (food.getExist())
        board.setCellType(food.getPos(), CellType::FOOD);
}

// ===================== 食物生成（照抄单人） =====================
void TwoPlayerMode::spawnFood()
{
    if (food.getExist()) return;
    int max = 1000;
    while (max--)
    {
        food.update(board.getWidth(), board.getHeight());
        if (board.isValidPosition(food.getPos()) &&
            board.getCellType(food.getPos()) == CellType::EMPTY)
        {
            board.setCellType(food.getPos(), CellType::FOOD);
            food.setExist(true);
            return;
        }
    }
    // 兜底：顺序找一个空格
    for (int x = 1; x < board.getWidth() - 1; x++)
        for (int y = 1; y < board.getHeight() - 1; y++)
        {
            Position p{ x, y };
            if (board.getCellType(p) == CellType::EMPTY)
            {
                food.setPos(p);
                board.setCellType(p, CellType::FOOD);
                food.setExist(true);
                return;
            }
        }
}

// ===================== 输入 =====================
void TwoPlayerMode::handleInput(Function key)
{
    switch (key)
    {
    // ---- P1: WASD ----
    case Function::Up:    snake1.changeDirection(Direction::UP);    started.store(true); break;
    case Function::Down:  snake1.changeDirection(Direction::DOWN);  started.store(true); break;
    case Function::Left:  snake1.changeDirection(Direction::LEFT);  started.store(true); break;
    case Function::Right: snake1.changeDirection(Direction::RIGHT); started.store(true); break;
    case Function::Boost1:
        snake1.toggleSpeed();   // P1 独立加速
        break;

    // ---- P2: 方向键 ----
    case Function::UpTwo:    snake2.changeDirection(Direction::UP);    started.store(true); break;
    case Function::DownTwo:  snake2.changeDirection(Direction::DOWN);  started.store(true); break;
    case Function::LeftTwo:  snake2.changeDirection(Direction::LEFT);  started.store(true); break;
    case Function::RightTwo: snake2.changeDirection(Direction::RIGHT); started.store(true); break;
    case Function::Boost2:
        snake2.toggleSpeed();   // P2 独立加速
        break;

    default:
        break;
    }
}

// ===================== 碰撞判定（撞墙/自撞照抄单人 + 撞对方身） =====================
// move() 之后调用
bool TwoPlayerMode::checkCollision(Snake* self, Snake* other)
{
    Position head = self->get_new_head();

    // 撞墙 / 越界（照抄单人）
    if (head.x < 1 || head.x > board.getWidth() - 2 ||
        head.y < 1 || head.y > board.getHeight() - 2)
        return true;

    // 自撞（照抄单人：从 body[1] 开始，跳过本步将移走的旧尾以免误判）
    const auto& body = self->getBody();
    for (size_t i = 1; i + 1 < body.size(); ++i)
        if (head == body[i]) return true;

    // 撞对方身体，含对方头
    const auto& ob = other->getBody();
    for (size_t i = 0; i < ob.size(); ++i)
        if (head == ob[i]) return true;

    return false;
}

// ===================== 结算 =====================
void TwoPlayerMode::finalize()
{
    if (gameOver.load()) return;   // 只结算一次
    if (dead1.load() && dead2.load())
    {
        // 同时死亡：比长度，长者为胜，等长平局
        int l1 = snake1.getLength();
        int l2 = snake2.getLength();
        winner.store((l1 > l2) ? 1 : (l2 > l1) ? 2 : 0);
    }
    else if (dead1.load())
        winner.store(2);   // 一方死亡，对方赢
    else if (dead2.load())
        winner.store(1);
    gameOver.store(true);
}

// ===================== 单条蛇的移动线程 =====================
// 每步判定一次，同单人
// 线程内累计时间，达到 interval 走一步
// 两蛇速度独立，move 加锁
void TwoPlayerMode::snakeThread(Snake* self, Snake* other,
                                std::atomic<bool>* selfDead,
                                std::atomic<bool>* otherDead)
{
    int acc = 0;
    while (running.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(FRAME_MS));

        if (paused.load()) { acc = 0; continue; }   // 暂停：冻结线程，不累计不移动

        if (!started.load()) { acc = 0; continue; }   // 准备阶段不移动
        if (selfDead->load()) continue;               // 已死的蛇不再动

        acc += FRAME_MS;
        int interval = GameSpec::GAME_SPEED / self->getSpeed();   // 普通350ms / 加速200ms
        if (acc >= interval)
        {
            acc -= interval;
            std::lock_guard<std::mutex> lock(mtx);
            if (selfDead->load()) continue;

            self->move();   // 移动是蛇自己的事（照抄单人）

            // 死亡判定在移动完成后
            if (checkCollision(self, other))
            {
                self->setdead();
                selfDead->store(true);
                finalize();
            }
            else if (self->get_new_head() == other->get_new_head())
            {
                // 两蛇头相撞 → 都死
                self->setdead();
                other->setdead();
                selfDead->store(true);
                otherDead->store(true);
                finalize();
            }
            else
            {
                // 食物：吃到 → 增长 + 重新生成（照抄单人逻辑）
                if (self->get_new_head() == food.getPos())
                {
                    self->setgrowing();
                    food.setExist(false);
                    spawnFood();
                }
                // 维护棋盘标记（照抄单人：擦旧尾、写蛇身、写头、写食物）
                for (const auto& p : self->getBody()) board.setCellType(p, CellType::SNAKE_BODY);
                board.setCellType(self->get_new_head(), CellType::SNAKE_HEAD);
                board.setCellType(self->getOldTail(), CellType::EMPTY);
                if (food.getExist()) board.setCellType(food.getPos(), CellType::FOOD);
            }
        }
    }
}

// ===================== 线程管理 =====================
void TwoPlayerMode::stopThreads()
{
    running.store(false);
    if (thread1.joinable()) thread1.join();
    if (thread2.joinable()) thread2.join();
}

void TwoPlayerMode::stop()
{
    stopThreads();
}

void TwoPlayerMode::update()
{
}

// ===================== 渲染（草地只监视变化） =====================
// 增量渲染，仅处理头和食物变化
// BOARD_X0/BOARD_Y0 见 render.h

// 增量渲染，照抄单人，每帧执行：
//   1) 非增长帧擦旧尾
//   2) 画头
//   3) 画头后一节
// initAt 初始化 new_head / old_tail
void TwoPlayerMode::drawSnakeMature(Snake* self, int headColor, int bodyColor)
{
    if (!screen || !self) return;
    const int step = GameSpec::getCellStep();
    const int size = GameSpec::getCellSize();

    std::lock_guard<std::mutex> lock(mtx);

    // 1) 擦旧蛇尾（增长那帧不擦，与单人逻辑一致）
    if (!self->isGrowing())
    {
        screen->draw_retangle(BOARD_X0 + step * self->getOldTail().x,
                              BOARD_Y0 + step * self->getOldTail().y,
                              size, size, Color[EMPTY]);
    }

    // 2) 画蛇头（专属头色）
    const Position& head = self->get_new_head();
    screen->draw_retangle(BOARD_X0 + step * head.x,
                          BOARD_Y0 + step * head.y,
                          size, size, headColor);

    // 3) 画蛇头后一节（专属身色）
    if (self->getBody().size() > 1)
    {
        const Position& nextHead = self->getBody()[1];
        screen->draw_retangle(BOARD_X0 + step * nextHead.x,
                              BOARD_Y0 + step * nextHead.y,
                              size, size, bodyColor);
    }
}

void TwoPlayerMode::render_full()
{
    if (!screen) return;
    int s1, s2;
    {
        std::lock_guard<std::mutex> lock(mtx);
        // 整盘清屏 + 画墙/食物/蛇1（只调用一次）
        renderer.render(board, snake1, food.getPos(), screen);
        // 首帧把蛇2整条按专属色画上（render 只画了 snake1）
        renderer.renderSnake(board, snake2, screen);

        // 记录本帧食物位置，供 render() 的“擦除上一帧食物”逻辑做基准
        lastFoodPos = food.getPos();

        // 体力在锁内读取
        s1 = snake1.getStamina();
        s2 = snake2.getStamina();
    }

    // 右侧栏绘制一次
    const int panelW = GameSpec::PANEL_W;
    const int panelX = screen->getWidth() - panelW;
    const int panelH = screen->getHeight();
    screen->draw_retangle(panelX, 0, panelW, panelH, 0x000000);
    screen->draw_retangle(panelX, 0, panelW, 4, 0x00D4AA);
    screen->draw_retangle(panelX, panelH - 4, panelW, 4, 0x00D4AA);
    screen->draw_retangle(panelX, 0, 4, panelH, 0x00D4AA);
    screen->draw_retangle(panelX + panelW - 4, 0, 4, panelH, 0x00D4AA);
    Font::drawText(screen, panelX + 16, 24, "P1", snake1.getBodyColor(), 2);
    Font::drawText(screen, panelX + 16, panelH / 2, "P2", snake2.getBodyColor(), 2);
    // 体力区：P1/P2 各自长度数字下方（标签 STA + 当前/上限，居中绘制）
    renderer.renderStaminaPanel(screen, 84, Snake::MAX_STAMINA, s1);
    renderer.renderStaminaPanel(screen, 360, Snake::MAX_STAMINA, s2);
    drawSideNumbers();
}

// 后续仅更新数值
void TwoPlayerMode::drawSideNumbers()
{
    if (!screen) return;
    int l1, l2, s1, s2;
    {
        std::lock_guard<std::mutex> lock(mtx);
        l1 = snake1.getLength();
        l2 = snake2.getLength();
        s1 = snake1.getStamina();
        s2 = snake2.getStamina();
    }
    const int panelW = GameSpec::PANEL_W;
    const int panelX = screen->getWidth() - panelW;
    const int scale = 1;
    const int numH = 16 * scale;

    // P1 长度
    int y1 = 24 + 16 * 2 + 8;
    screen->draw_retangle(panelX + 4, y1, panelW - 8, numH, 0x000000);
    char b1[16]; snprintf(b1, sizeof(b1), "LEN:%d", l1);
    Font::drawText(screen, panelX + 16, y1, b1, 0xFFFFFF, scale);

    // P2 长度
    int y2 = screen->getHeight() / 2 + 16 * 2 + 8;
    screen->draw_retangle(panelX + 4, y2, panelW - 8, numH, 0x000000);
    char b2[16]; snprintf(b2, sizeof(b2), "LEN:%d", l2);
    Font::drawText(screen, panelX + 16, y2, b2, 0xFFFFFF, scale);

    // 体力数值（标签 STA 在 render_full 已画）：P1 在长度下方、P2 在长度下方
    renderer.renderStaminaOnly(screen, 96, Snake::MAX_STAMINA, s1);
    renderer.renderStaminaOnly(screen, 372, Snake::MAX_STAMINA, s2);
}

// 开局提示，缓存覆盖区域像素
void TwoPlayerMode::showStartHint()
{
    if (!screen || hintActive) return;   // 只记录/画一次
    const char* tip = "PRESS WASD / ARROWS TO START";
    const int scale = 2;
    int tw = Font::textWidth(tip, scale);
    int tx = (screen->getWidth() - tw) / 2;
    int ty = screen->getHeight() / 2;
    hintX = tx - 4; hintY = ty - 4; hintW = tw + 8; hintH = 16 * scale + 8;

    int* fb = screen->getFrameBuffer();
    int W  = screen->getWidth();
    hintBuf.assign((size_t)hintW * hintH, 0);
    for (int r = 0; r < hintH; ++r)
    {
        int yy = hintY + r;
        if (yy < 0 || yy >= screen->getHeight()) continue;
        const int* src = fb + (size_t)yy * W + hintX;
        memcpy(&hintBuf[(size_t)r * hintW], src, (size_t)hintW * sizeof(int));
    }
    Font::drawText(screen, tx, ty, tip, 0xFFFFFF, scale);
    hintActive = true;
}

// 方向键触发，写回缓存像素
void TwoPlayerMode::clearStartHint()
{
    if (!screen || !hintActive) return;
    int* fb = screen->getFrameBuffer();
    int W  = screen->getWidth();
    for (int r = 0; r < hintH; ++r)
    {
        int yy = hintY + r;
        if (yy < 0 || yy >= screen->getHeight()) continue;
        int* dst = fb + (size_t)yy * W + hintX;
        memcpy(dst, &hintBuf[(size_t)r * hintW], (size_t)hintW * sizeof(int));
    }
    hintActive = false;
}

void TwoPlayerMode::render()
{
    if (!screen) return;

    // ===== 同单人 render =====
    // 擦除上一帧食物格，绘制新食物
    const int step = GameSpec::getCellStep();
    const int size = GameSpec::getCellSize();
    Position foodPos; bool foodExist;
    {
        std::lock_guard<std::mutex> lock(mtx);
        foodPos = food.getPos();
        foodExist = food.getExist();
    }
    if (lastFoodPos.x >= 0 && lastFoodPos.x < board.getWidth() &&
        lastFoodPos.y >= 0 && lastFoodPos.y < board.getHeight())
    {
        screen->draw_retangle(BOARD_X0 + step * lastFoodPos.x,
                              BOARD_Y0 + step * lastFoodPos.y,
                              size, size, Color[EMPTY]);
    }
    // 画当前食物（共享一个；若本帧刚吃掉，food 已 respawn 到新位置）
    if (foodExist)
        screen->draw_retangle(BOARD_X0 + step * foodPos.x,
                              BOARD_Y0 + step * foodPos.y,
                              size, size, Color[FOOD]);
    lastFoodPos = foodPos;

    // 两条蛇各自用成熟增量渲染：无条件擦旧尾+画头+画头后一节（各用专属颜色）
    drawSnakeMature(&snake1, snake1.getHeadColor(), snake1.getBodyColor());
    drawSnakeMature(&snake2, snake2.getHeadColor(), snake2.getBodyColor());

    // 右侧栏只更新长度数字
    drawSideNumbers();

    // 游戏结束结算，增量绘制
    if (gameOver.load())
    {
        const int scale = 3;
        const char* title = "游戏结束";
        int w = Font::textWidth(title, scale);
        Font::drawText(screen, (screen->getWidth() - w) / 2, screen->getHeight() / 2 - 60,
                       title, 0xFF4040, scale);

        char result[32];
        if (winner.load() == 0)
            snprintf(result, sizeof(result), "DRAW");
        else
            snprintf(result, sizeof(result), "玩家%d 赢", winner.load());

        int rw = Font::textWidth(result, 2);
        Font::drawText(screen, (screen->getWidth() - rw) / 2, screen->getHeight() / 2,
                       result, 0xFFFFFF, 2);

        const char* hint = "PRESS MENU";
        int hw = Font::textWidth(hint, 2);
        Font::drawText(screen, (screen->getWidth() - hw) / 2, screen->getHeight() / 2 + 60,
                       hint, 0xAAAAAA, 2);
    }

    // 开局提示，缓存覆盖区域像素
    if (started.load())
    {
        if (hintActive) clearStartHint();
    }
    else if (!gameOver.load())
    {
        showStartHint();
    }
}

// ===================== 重置 =====================
void TwoPlayerMode::resetGame()
{
    stopThreads();      // 停旧线程
    initGame();         // 重建棋盘与两蛇初始状态
    paused.store(false);   // 清零暂停标记
    running.store(true);
    thread1 = std::thread(&TwoPlayerMode::snakeThread, this, &snake1, &snake2, &dead1, &dead2);
    thread2 = std::thread(&TwoPlayerMode::snakeThread, this, &snake2, &snake1, &dead2, &dead1);
}

const int TwoPlayerMode::FRAME_MS;
