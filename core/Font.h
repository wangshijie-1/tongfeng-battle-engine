#ifndef FONT_H
#define FONT_H

#include "Screen.h"

// 点阵字体，界面字符集
// 英文 8x8 手工录入，中文 16x16 由 _gen_*.py 从 ttf 生成
// 字符串按 utf-8 拆分，单字节查英文表，0xE0 开头的三字节查中文表
// 中文字模仅含界面用字，缺字显示空白
class Font
{
public:
    // 在 (x, y) 以 color 颜色、scale 缩放绘制 UTF-8 字符串（自动换行关闭，单行）
    static void drawText(Screen* scr, int x, int y, const char* text, int color, int scale = 1);

    // 计算字符串像素宽度（用于居中布局），scale 越大越宽
    static int textWidth(const char* text, int scale = 1);

    // 单个英文/数字字符宽度
    static int asciiWidth(int scale = 1) { return 8 * scale; }

    // 单个汉字宽度
    static int cnWidth(int scale = 1) { return 16 * scale; }

private:
    static void drawAscii(Screen* scr, int x, int y, char c, int color, int scale);
    static void drawCn(Screen* scr, int x, int y, unsigned int codepoint, int color, int scale);
    static const unsigned short* findCn(unsigned int codepoint);  // 找不到返回 nullptr
};

#endif
