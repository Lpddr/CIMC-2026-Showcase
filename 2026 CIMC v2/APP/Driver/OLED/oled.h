#ifndef __OLED_H
#define __OLED_H 

#include "gd32f4xx.h"
#include "stdlib.h"	
#ifndef u8
#define u8 uint8_t
#endif

#ifndef u16
#define u16 uint16_t
#endif

#ifndef u32
#define u32 uint32_t
#endif

//-----------------OLED端口移植---------------- 
//GND - GND
//VCC - 3.3V
//SCL - PB8 I2C2_SCL    
//SDA - PB9 I2C2_SDA 
#define RCU_LCD_SCL     RCU_GPIOB//SCL
#define PORT_LCD_SCL    GPIOB
#define GPIO_LCD_SCL    GPIO_PIN_8

#define RCU_LCD_SDA     RCU_GPIOB//SDA
#define PORT_LCD_SDA    GPIOB
#define GPIO_LCD_SDA    GPIO_PIN_9

//-----------------OLED端口定义---------------- 
#define OLED_SCL_Clr() gpio_bit_write(PORT_LCD_SCL, GPIO_LCD_SCL, RESET)//SCL
#define OLED_SCL_Set() gpio_bit_write(PORT_LCD_SCL, GPIO_LCD_SCL, SET)//SCL

#define OLED_SDA_Clr() gpio_bit_write(PORT_LCD_SDA, GPIO_LCD_SDA, RESET)//SDA
#define OLED_SDA_Set()gpio_bit_write(PORT_LCD_SDA, GPIO_LCD_SDA, SET)//SDA

//#define OLED_RES_Clr() GPIO_ResetBits(GPIOD,GPIO_Pin_4)//RES
//#define OLED_RES_Set() GPIO_SetBits(GPIOD,GPIO_Pin_4)



#define OLED_CMD  0	//写命令
#define OLED_DATA 1	//写数据

//void OLED_ClearPoint(u8 x,u8 y);
//void OLED_ColorTurn(u8 i);
//void OLED_DisplayTurn(u8 i);
//void I2C_Start(void);
//void I2C_Stop(void);
//void I2C_WaitAck(void);
//void Send_Byte(u8 dat);
//void OLED_WR_Byte(u8 dat,u8 mode);
//void OLED_DisPlay_On(void);
//void OLED_DisPlay_Off(void);
//void OLED_Refresh(void);
//void OLED_Clear(void);
//void OLED_DrawPoint(u8 x,u8 y,u8 t);
//void OLED_DrawLine(u8 x1,u8 y1,u8 x2,u8 y2,u8 mode);
//void OLED_DrawCircle(u8 x,u8 y,u8 r);
//void OLED_ShowChar(u8 x,u8 y,u8 chr,u8 size1,u8 mode);
//void OLED_ShowChar6x8(u8 x,u8 y,u8 chr,u8 mode);
//void OLED_ShowString(u8 x,u8 y,u8 *chr,u8 size1,u8 mode);
//void OLED_ShowNum(u8 x,u8 y,u32 num,u8 len,u8 size1,u8 mode);
//void OLED_ShowChinese(u8 x,u8 y,u8 num,u8 size1,u8 mode);
//void OLED_ScrollDisplay(u8 num,u8 space,u8 mode);
//void OLED_ShowPicture(u8 x,u8 y,u8 sizex,u8 sizey,u8 BMP[],u8 mode);
//void OLED_Init(void);
/*---------------- 通信控制模块 ----------------*/
void I2C_Start(void);                              // I2C通信起始信号（SCL高电平期间SDA下降沿）
void I2C_Stop(void);                               // I2C通信停止信号（SCL高电平期间SDA上升沿）
void I2C_WaitAck(void);                            // 等待I2C从设备的应答信号（检测SDA低电平）
void Send_Byte(u8 dat);                            // 通过I2C总线发送单字节数据（dat: 待发送字节）
void OLED_WR_Byte(u8 dat, u8 mode);                // 向OLED写入数据/命令 (dat: 内容, mode: 0=命令, 1=数据)

/*---------------- 显示控制模块 ----------------*/
void OLED_DisPlay_On(void);                        // 开启屏幕显示（退出休眠状态）
void OLED_DisPlay_Off(void);                       // 关闭屏幕显示（进入休眠节能模式）
void OLED_Refresh(void);                           // 将显存数据刷新到物理屏幕显示
void OLED_Clear(void);                             // 清空屏幕（全屏填充背景色）
void OLED_ColorTurn(u8 i);                         // 显示颜色翻转控制 (0:正常模式, 1:反色模式)
void OLED_DisplayTurn(u8 i);                       // 屏幕显示方向控制 (0:正常方向, 1:180度旋转)

/*---------------- 图形绘制模块 ----------------*/
void OLED_DrawPoint(u8 x, u8 y, u8 t);             // 在 (x,y) 绘制像素点 (t=1:点亮, t=0:熄灭)
void OLED_ClearPoint(u8 x, u8 y);                  // 清除屏幕坐标 (x,y) 的像素点
void OLED_DrawLine(u8 x1, u8 y1, u8 x2, u8 y2, u8 mode); // 绘制直线 (起点x1,y1 终点x2,y2, mode:0=绘制/1=擦除)
void OLED_DrawCircle(u8 x, u8 y, u8 r);             // 绘制圆形 (圆心x,y 半径r)
void OLED_ShowPicture(u8 x, u8 y, u8 sizex, u8 sizey, u8 BMP[], u8 mode); // 显示位图 (坐标x,y 尺寸sizex×sizey 数据BMP)

/*---------------- 字符显示模块 ----------------*/
void OLED_ShowChar(u8 x, u8 y, u8 chr, u8 size1, u8 mode); // 显示ASCII字符 (坐标x,y 字符chr 字号size1 模式mode)
void OLED_ShowChar6x8(u8 x, u8 y, u8 chr, u8 mode);// 显示6x8小字字符 (坐标x,y 字符chr 模式mode)
void OLED_ShowString(u8 x, u8 y, u8 *chr, u8 size1, u8 mode); // 显示字符串 (坐标x,y 字符串chr 字号size1 模式mode)
void OLED_ShowNum(u8 x, u8 y, u32 num, u8 len, u8 size1, u8 mode); // 显示数字 (坐标x,y 数值num 位数len 字号size1)
void OLED_ShowChinese(u8 x, u8 y, u8 num, u8 size1, u8 mode); // 显示预存汉字 (坐标x,y 汉字索引num 字号size1)

/*---------------- 实用功能模块 ----------------*/
void OLED_ScrollDisplay(u8 num, u8 space, u8 mode); // 滚屏显示控制 (num: 行数, space: 间隔, mode: 方向)
void OLED_Init(void);                              // OLED显示屏初始化（配置I2C通信和显存）

#endif

