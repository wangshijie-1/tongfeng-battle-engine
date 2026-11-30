#include "SingleMode.h"
#include <vector>
#include <cstdio>

// 历史最高分（跨局持久化，编译期零值）
static int g_highScore = 0;

SingleMode::SingleMode() :
    board(GameSpec::getGridW(Screen::get_screen()->getWidth()),
          GameSpec::getGridH(Screen::get_screen()->getHeight())),
    food({0, 0}, GameSpec::getCellSize(), Color[FOOD]),
    scr(nullptr),
    hasSave(false)
{
    scr = Screen::get_screen();
    initGame();
}

SingleMode::~SingleMode()
{
}

void SingleMode::handleInput(Function key)
{
    Direction dir = Direction::NONE;
    switch (key)
    {
    case Function::Up:
    case Function::UpTwo:
        dir = Direction::UP;
        break;
    case Function::Down:
    case Function::DownTwo:
        dir = Direction::DOWN;
        break;
    case Function::Left:
    case Function::LeftTwo:
        dir = Direction::LEFT;
        break;
    case Function::Right:
    case Function::RightTwo:
        dir = Direction::RIGHT;
        break;
    default:
        break;
    }

    if (dir != Direction::NONE)
    {
        snake.changeDirection(dir);
    }
}

void SingleMode::update()
{
    if (gameOver)
        return;

    // 食物 20 秒未食用则重新生成
    // 擦除旧食物格，调用 spawnFood
    // 刷新生成时间
    if (food.getExist())
    {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - foodSpawnTime).count();
        if (elapsed >= FOOD_LIFETIME_MS)
        {
            board.setCellType(food.getPos(), CellType::EMPTY);
            food.setExist(false);
            spawnFood();
        }
    }

    snake.move();

    // 撞墙判定在写 Board 之前
    if (checkCollision())
    {
        snake.setdead();
        gameOver = true;
        return;
    }

    spawnFood();

    if (snake.get_new_head() == food.getPos())
    {
        snake.setgrowing();
        food.setExist(false);
        // 分数按 getLength()+1 计算

        int cur = snake.getLength() + 1;
        updateHighScore(cur);
        renderer.renderScoreOnly(scr, cur, g_highScore);
    }

    for (auto it = snake.getBody().begin(); it != snake.getBody().end(); ++it)
    {
        board.setCellType(*it, CellType::SNAKE_BODY);
    }
    board.setCellType(snake.get_new_head(), CellType::SNAKE_HEAD);
    board.setCellType(snake.getOldTail(), CellType::EMPTY);
    // 本帧已吃掉，跳过 FOOD 标记

    if (food.getExist())
        board.setCellType(food.getPos(), CellType::FOOD);

    // 胜利检测（单人模式）：蛇身填满所有有效草地格即获胜
    if (snake.getLength() >= freeCells)
    {
        won = true;
        gameOver = true;
        updateHighScore(getScore());
    }
}

void SingleMode::render_full()
{
    renderer.render(board, snake, food.getPos(), scr);
    // 首帧完成后绘制右侧分数侧栏
    renderer.renderScorePanel(scr, snake.getLength(), g_highScore);
    // 体力区：标签 STA + 当前/上限（位于分数数字下方，与分数同为“实时状态”）
    renderer.renderStaminaPanel(scr, 96, Snake::MAX_STAMINA, snake.getStamina());
}

void SingleMode::render()
{
    // 擦除上一帧食物格，绘制新食物
    const int cell_step = GameSpec::getCellSize() + GameSpec::getGap();
    const int cell_size = GameSpec::getCellSize();
    if (lastFoodPos.x >= 0 && lastFoodPos.y >= 0 &&
        lastFoodPos.x < board.getWidth() && lastFoodPos.y < board.getHeight())
    {
        scr->draw_retangle(BOARD_X0 + cell_step * lastFoodPos.x,
                           BOARD_Y0 + cell_step * lastFoodPos.y,
                           cell_size, cell_size, Color[EMPTY]);
    }
    renderer.render_snake_food(board, snake, food.getPos(), scr);
    lastFoodPos = food.getPos();

    // 每帧刷新体力数值（体力随每步移动变化，标签 STA 已在 render_full 画好）
    renderer.renderStaminaOnly(scr, 108, Snake::MAX_STAMINA, snake.getStamina());
}

void SingleMode::initGame()
{
    // 根据当前 GameSpec 配置重建 Board，确保尺寸与配置同步
    int screenH = scr ? scr->getHeight() : GameSpec::SCREEN_H_DEFAULT;
    int screenW = scr ? scr->getWidth()  : GameSpec::BOARD_RENDER_W;
    board = Board(GameSpec::getGridW(screenW), GameSpec::getGridH(screenH));

    // 重新建立墙壁
    for (int i = 0; i < board.getWidth(); i++)
    {
        board.setCellType({i, 0}, CellType::WALL);
        board.setCellType({i, board.getHeight() - 1}, CellType::WALL);
    }
    for (int i = 0; i < board.getHeight(); i++)
    {
        board.setCellType({0, i}, CellType::WALL);
        board.setCellType({board.getWidth() - 1, i}, CellType::WALL);
    }

    // 有效格子数，扣除四周墙
    freeCells = (board.getWidth() - 2) * (board.getHeight() - 2);
    won = false;

    // 蛇头必须落在墙内活动区 [2, width-3]×[2, height-3]。
    int headMinX = 2, headMaxX = board.getWidth() - 3;
    int headMinY = 2, headMaxY = board.getHeight() - 3;
    if (headMinX > headMaxX) headMaxX = headMinX;
    if (headMinY > headMaxY) headMaxY = headMinY;
    Position head = { rand_int(headMinX, headMaxX), rand_int(headMinY, headMaxY) };

    // 尾部位置限制在活动区
    Position offsets[4] = { {0, -1}, {0, 1}, {-1, 0}, {1, 0} };
    int idx = rand_int(0, 3);            // 决定初始朝向
    Position tail = head + offsets[idx];
    // 越界时调整方向，初始朝向与尾部对齐

    if (!(tail.x >= 1 && tail.x <= board.getWidth() - 2 &&
          tail.y >= 1 && tail.y <= board.getHeight() - 2))
    {
        for (int k = 0; k < 4; k++)
        {
            Position t = head + offsets[k];
            if (t.x >= 1 && t.x <= board.getWidth() - 2 &&
                t.y >= 1 && t.y <= board.getHeight() - 2)
            {
                tail = t;
                idx = k;
                break;
            }
        }
    }
    snake = Snake(head, tail);

    Direction initDir;
    switch (idx)
    {
    case 0: initDir = Direction::DOWN;  break;
    case 1: initDir = Direction::UP;    break;
    case 2: initDir = Direction::RIGHT; break;
    case 3: initDir = Direction::LEFT;  break;
    }
    snake.setDirection(initDir);
    // 用配置中的起步速度初始化
    snake.set_speed(GameSpec::getStartSpeed());

    // 清除上一局食物状态
    food.setExist(false);
    spawnFood();
    for (auto it = snake.getBody().begin(); it != snake.getBody().end(); ++it)
    {
        board.setCellType(*it, CellType::SNAKE_BODY);
    }
    board.setCellType(snake.get_new_head(), CellType::SNAKE_HEAD);
    board.setCellType(food.getPos(), CellType::FOOD);


    lastFoodPos = food.getPos();   // 初始化 lastFoodPos
}

void SingleMode::spawnFood()
{
    if (food.getExist())
        return;

    int max = 1000;
    while (max--)
    {
        food.update(board.getWidth(), board.getHeight());
        if (board.isValidPosition(food.getPos()) && board.getCellType(food.getPos()) == CellType::EMPTY)
        {
            board.setCellType(food.getPos(), CellType::FOOD);
            food.setExist(true);
            break;
        }
    }
    if (!food.getExist())
    {
        for (int x = 1; x < board.getWidth() - 1; x++)
        {
            for (int y = 1; y < board.getHeight() - 1; y++)
            {
                if (board.getCellType({x, y}) == CellType::EMPTY)
                {
                    // food.pos 与 Board 标记同步

                    food.setPos(Position{ x, y });
                    board.setCellType(food.getPos(), CellType::FOOD);
                    food.setExist(true);
                    break;
                }
            }
            if (food.getExist()) break;
        }
    }

    // 食物生成后刷新 20 秒计时
    if (food.getExist())
        foodSpawnTime = std::chrono::steady_clock::now();
}

bool SingleMode::checkCollision()
{
    Position head = snake.get_new_head();

    if (head.x < 1 || head.x > board.getWidth() - 2 ||
        head.y < 1 || head.y > board.getHeight() - 2)
    {
        return true;
    }

    auto body = snake.getBody();
    for (size_t i = 1; i < body.size(); ++i)
    {
        if (head == body[i])
            return true;
    }
    return false;
}

// 存档，保存整局状态
void SingleMode::saveState()
{
    saveData.snakeBody = snake.getBody();
    saveData.snakeDirection = snake.getDirection();
    saveData.snakeGrowing = snake.isGrowing();
    saveData.snakeDead = snake.is_dead();
    saveData.snakeNewHead = snake.get_new_head();
    saveData.snakeOldTail = snake.getOldTail();
    saveData.snakeSpeed = snake.getSpeed();
    saveData.snakeStamina = snake.getStamina();

    saveData.foodPos = food.getPos();
    saveData.foodExist = food.getExist();

    saveData.boardCells.clear();
    for (int y = 0; y < board.getHeight(); ++y)
    {
        for (int x = 0; x < board.getWidth(); ++x)
        {
            Position pos{ x, y };
            CellType type = board.getCellType(pos);
            if (type != CellType::EMPTY)
            {
                saveData.boardCells.push_back({ pos, type });
            }
        }
    }

    saveData.win = won;
    saveData.valid = true;
    hasSave = true;
}

// 读档
void SingleMode::loadState()
{
    if (!saveData.valid)
        return;

    // 1) 蛇
    snake.restore(saveData.snakeBody,
                  saveData.snakeDirection,
                  saveData.snakeGrowing,
                  saveData.snakeDead,
                  saveData.snakeNewHead,
                  saveData.snakeOldTail,
                  saveData.snakeSpeed,
                  saveData.snakeStamina);

    // 2) 食物
    food = Food(saveData.foodPos, GameSpec::getCellSize(), Color[FOOD]);
    food.setExist(saveData.foodExist);
    // 20 秒计时从当前重新起算
    foodSpawnTime = std::chrono::steady_clock::now();

    // 3) 棋盘
    for (int y = 0; y < board.getHeight(); ++y)
    {
        for (int x = 0; x < board.getWidth(); ++x)
        {
            board.setCellType({x, y}, CellType::EMPTY);
        }
    }
    for (const auto& rec : saveData.boardCells)
    {
        board.setCellType(rec.pos, rec.type);
    }

    // 4) 接着跑
    hasSave = true;
    gameOver = false;

    // 读档后恢复状态
    won = saveData.win;
    freeCells = (board.getWidth() - 2) * (board.getHeight() - 2);
}

// 格子大小变更后重建
void SingleMode::recalcBoard()
{
    initGame();
}

// 配置变更后清存档
void SingleMode::clearSave()
{
    hasSave = false;
    saveData.valid = false;
}

// 重置为新游戏
void SingleMode::resetGame()
{
    gameOver = false;
    hasSave = false;
    saveData.valid = false;
    initGame();
}

int SingleMode::getHighScore()
{
    return g_highScore;
}

void SingleMode::updateHighScore(int score)
{
    if (score > g_highScore)
        g_highScore = score;
}

void SingleMode::boostSpeed()
{
    snake.toggleSpeed();
}