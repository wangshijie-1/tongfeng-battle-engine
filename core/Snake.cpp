

#include "Snake.h"

using namespace std;


/**
 * @brief 蛇的默认构造函数
 */
Snake::Snake() :
    body{ {2,2},{2,3} },
    currentDirection(Direction::LEFT),
    nextDirection(Direction::LEFT),
    growing(false),
    dead(false),
    new_head({30,30}),
    old_tail({1,1}),
    speed(20),
    stamina(100)
{
    // 如果蛇头和蛇尾在同一行, 且蛇头在蛇尾的右边, 则默认向右
    if (body[0].y == body[1].y && body[0].x > body[1].x)
    {
        currentDirection = Direction::RIGHT;
        nextDirection = Direction::RIGHT;
    }
}

/**
 * @brief 蛇的构造函数,默认向左
 * 
 * @param head 蛇头位置
 * @param tail 蛇尾位置
*/
Snake::Snake(Position head, Position tail) :
    body{ head, tail },
    currentDirection(Direction::LEFT),
    nextDirection(Direction::LEFT),
    growing(false),
    dead(false),
    new_head(head),
    old_tail({ 1,1 }),
    speed(20),
    stamina(100)
{

}

/**
 * @brief 蛇的析构函数
 * 
*/
Snake::~Snake()
{

}

/**
 * @brief 蛇的移动函数
 * 
*/
void Snake::move()
{
    // 如果下一个方向和当前方向相反, 则不改变方向
    if (!isOppositeDirection(currentDirection, nextDirection))
    {
        currentDirection = nextDirection;
    }

    //先计算 new Head Position
    Position newHead = body.front();
    switch (currentDirection)
    {
    case Direction::UP: newHead.y--; break;
    case Direction::DOWN: newHead.y++;break;
    case Direction::LEFT: newHead.x--; break;
    case Direction::RIGHT: newHead.x++; break;

    }


    //Add new head
    body.push_front(newHead);
    new_head = newHead;

    //Remove tail(unless growing)
    if (!growing)
    {
        old_tail = body.back();
        body.pop_back();
    }
    else
    {
        growing = false;
    }

    // 体力：加速每步 -1，正常每步 +1，范围 [0, MAX_STAMINA]
    if (isBoosting())
    {
        stamina = (stamina > 0) ? (stamina - 1) : 0;
        // 体力归零，强制降速，禁用加速
        // 仅归零时处理一次
        if (stamina == 0)
        {
            canBoost = false;
            speed = GameSpec::getStartSpeed();
        }
    }
    else
    {
        stamina = (stamina < MAX_STAMINA) ? (stamina + 1) : MAX_STAMINA;
        // 恢复 10 点后允许加速
        if (stamina > 10)
            canBoost = true;
    }
}

// 双人模式出生，head 沿反方向生成 len 节身体
// 仅设置蛇身，Board 占用由 Mode 标记
void Snake::initAt(const Position& head, Direction dir, int len)
{
    body.clear();
    int dx = 0, dy = 0;
    switch (dir)
    {
    case Direction::UP:    dy = 1;  break;   // 身体在头下方
    case Direction::DOWN:  dy = -1; break;
    case Direction::LEFT:  dx = 1;  break;   // 身体在头右侧
    case Direction::RIGHT: dx = -1; break;
    default: break;
    }
    for (int i = 0; i < len; i++)
        body.push_back({ head.x + dx * i, head.y + dy * i });

    currentDirection = dir;
    nextDirection = dir;
    growing = false;
    dead = false;
    speed = GameSpec::getStartSpeed();
    stamina = 100;
    canBoost = true;   // 出生体力满值，允许加速

    // 出生时初始化 new_head / old_tail
    new_head = body.front();
    old_tail = body.back();
}

/**
 *@brief 更新下一个方向，移动时在move()中拦截180°掉头
 * 
 * @param dir 新方向
 */
void Snake::changeDirection(Direction dir)
{
    nextDirection = dir;
}

/**
 *@brief 直接设置当前与下一个方向。用于开局/重置，绕过180°拦截
 * 
 * @param dir 新方向
 */
void Snake::setDirection(Direction dir)
{
    currentDirection = dir;
    nextDirection = dir;
}

/**
 *@brief 从存档恢复蛇的完整状态。
 *       “继续游戏”时由 SingleMode::loadState 调用，直接覆盖所有成员，
 *
 * @param body     蛇身（头在前，尾在后）
 * @param dir      当前/下一个方向
 * @param growing  是否在生长中
 * @param dead     是否死亡
 * @param newHead  新头部位置
 * @param oldTail  旧尾部位置
 * @param length   长度
 * @param speed    速度
 * @param stamina  体力
 */
void Snake::restore(const std::deque<Position>& body,
                    Direction dir,
                    bool growing,
                    bool dead,
                    const Position& newHead,
                    const Position& oldTail,
                    int speed,
                    int stamina)
{
    this->body = body;
    this->currentDirection = dir;
    this->nextDirection = dir;
    this->growing = growing;
    this->dead = dead;
    this->new_head = newHead;
    this->old_tail = oldTail;
    this->speed = speed;
    this->stamina = stamina;

    // 旧存档无 canBoost 字段，按体力 > 10 推断
    // 残留加速档时恢复正常速度
    canBoost = (stamina > 10);
    if (!canBoost && this->speed == GameSpec::getBoostSpeed())
        this->speed = GameSpec::getStartSpeed();
}

const int Snake::MAX_STAMINA;



