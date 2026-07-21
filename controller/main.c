/******************************************************************************
 * Gesture-Controlled Wi-Fi Robot - TM4C123 controller
 *
 * Reads MPU-6050 Accel X/Y over I2C1, maps tilt to F/B/L/R/S, and sends
 * commands toward the ESP32 SoftAP robot (UART AT / TCP path).
 *
 * Pins: PA6 SCL, PA7 SDA; PF1/PF2/PF3 RGB feedback LEDs
 * Set SoftAP credentials below before flashing (placeholders only).
 ******************************************************************************/
#include "TM4C123.h"
#include <string.h>

void SystemInit (void)
{
      /* --------------------------FPU settings ----------------------------------*/
    #if (__FPU_USED == 1)
        SCB->CPACR |= ((3UL << 10*2) |                 /* set CP10 Full Access */
                  (3UL << 11*2)  );               /* set CP11 Full Access */
    #endif
}

#define PWR_MGMT_1         0x6B                // (Pg # 40)
#define ACCEL_CONFIG       0x1C                // (Pg # 15)
//Macros
#define 	UART_FR_TX_FF				0x20								//UART Transmit FIFO Full
#define 	UART_FR_RX_FE				0x10								//UART Receive FIFO Empty

#define RCGC_I2C 			(*(volatile unsigned long *) 0x400FE620)		// Clock gating control for I2C  (Pg # 348)
#define RCGC_UART			(*((volatile unsigned long*)0x400FE618))
#define RCGC_GPIO			(*(volatile unsigned long *) 0x400FE608)		// Clock gating control for GPIO (Pg # 340)

// I2C Register Sets 
#define I2C_SLAVE_ADDR         (*(volatile unsigned long *) 0x40021000)    // (Pg # 1019)    
#define I2C_CONTROL            (*(volatile unsigned long *) 0x40021004)    // (Pg # 1020)
#define I2C_STATUS             (*(volatile unsigned long *) 0x40021004)    // (Pg # 1020)
#define I2C_DATA               (*(volatile unsigned long *) 0x40021008)    // (Pg # 1025)
#define I2C_TIME_PERIOD        (*(volatile unsigned long *) 0x4002100C)    // (Pg # 1026)
#define I2C_CONFIG             (*(volatile unsigned long *) 0x40021020)    // (Pg # 1031)

// UART2 Register Sets 
#define 	UART2_CTL					(*((volatile unsigned long*)0x4000E030))
#define  	UART2_IBRD					(*((volatile unsigned long*)0x4000E024))
#define  	UART2_FBRD					(*((volatile unsigned long*)0x4000E028))
#define 	UART2_LCRH					(*((volatile unsigned long*)0x4000E02C))
#define 	UART2_CC					(*((volatile unsigned long*)0x4000EFC8))
#define 	UART2_FR					(*((volatile unsigned long*)0x4000E018))
#define 	UART2_DR					(*((volatile unsigned long*)0x4000E000))

// UART0 Register Sets 
#define 	UART0_CTL					(*((volatile unsigned long*)0x4000C030))
#define  	UART0_IBRD					(*((volatile unsigned long*)0x4000C024))
#define  	UART0_FBRD					(*((volatile unsigned long*)0x4000C028))
#define 	UART0_LCRH					(*((volatile unsigned long*)0x4000C02C))
#define 	UART0_CC					(*((volatile unsigned long*)0x4000CFC8))
#define 	UART0_FR					(*((volatile unsigned long*)0x4000C018))
#define 	UART0_DR					(*((volatile unsigned long*)0x4000C000))
    
// GPIO A Register Sets
#define GPIOA_DEN              (*(volatile unsigned long *) 0x4000451C)    // (Pg # 682)
#define GPIOA_AFSEL            (*(volatile unsigned long *) 0x40004420)    // (Pg # 671)
#define GPIOA_PCTL             (*(volatile unsigned long *) 0x4000452C)    // (Pg # 688)
#define GPIOA_OD               (*(volatile unsigned long *) 0x4000450C)    // (Pg # 676)
#define GPIOA_DIR              (*(volatile unsigned long *) 0x40004400)    // (Pg # 663)
#define GPIOA_DATA             (*(volatile unsigned long *) 0x400043FC)    // (Pg # 662)

// GPIO D Register Sets
#define GPIOD_AFSEL		(*((volatile unsigned long*)0x40007420))
#define GPIOD_PCTL		(*((volatile unsigned long*)0x4000752C))
#define GPIOD_DEN		(*((volatile unsigned long*)0x4000751C))
#define GPIOD_DIR		(*((volatile unsigned long*)0x40007400))
#define GPIOD_LOCK    	(*((volatile unsigned long*)0x40007520))
#define GPIOD_CR       	(*((volatile unsigned long*)0x40007524))

// GPIO F Register Sets
#define GPIOF_DEN              (*(volatile unsigned long *) 0x4002551C)    // (Pg # 682)
#define GPIOF_DIR              (*(volatile unsigned long *) 0x40025400)    // (Pg # 663)
#define GPIOF_DATA             (*(volatile unsigned long *) 0x400253FC)    // (Pg # 662)

unsigned char ACCEL_data[6] = {0, 0, 0, 0, 0, 0};

void Delay(unsigned long period)
{
    unsigned int i; 
    for(i = 0; i < period; i++);
}

void UART2Init(void)
{
	//Enable clock for UART2 and GPIO PortD
	RCGC_UART   |= 0x4;
	RCGC_GPIO   |= 0x8;

	// Unlock D7
	GPIOD_LOCK	 = 0x4C4F434B;
	GPIOD_CR 	|= 0x80;
    
	// Configure GPIO as UART (AFSEL,PCTL,DEN)
	GPIOD_DEN 	|= 0xC0;
	GPIOD_AFSEL |= 0xC0;
	GPIOD_PCTL 	= (GPIOD_PCTL & 0x00FFFFFF) | 0x11000000;
	
	//Disable UART
	UART2_CTL &= 0xFFFFFFFE;
	
	//Select system clock/PIOSC as UART Baud clock
	UART2_CC  &= 0xFFFFFFF0;
	
	//Set Baud Rate
	UART2_IBRD = 0x8;
	UART2_FBRD = 0x2C;
	
	//8bit word length,no parity bit,one stop bit,FIFOs enable
	UART2_LCRH = (UART2_LCRH & 0xF5) | 0x70;
	
	//Enable UART
	UART2_CTL |= 0x1;

}
void UART0Init(void)
{
	//Enable clock for UART0 and GPIO PortA
	RCGC_UART |= 0x1;
	RCGC_GPIO |= 0x1;
	
	// Configure GPIO as UART (AFSEL,PCTL,DEN)
	GPIOA_DEN 	|= 0x3;
	GPIOA_AFSEL |= 0x3;
	GPIOA_PCTL 	= (GPIOA_PCTL & 0xFFFFFF00) | 0x11;
	
	//Disable UART
	UART0_CTL &= 0xFFFFFFFE;
	
	//Select system clock/PIOSC as UART Baud clock
	UART0_CC &= 0xFFFFFFF0;
	
	//Set Baud Rate
	UART0_IBRD = 0x8;
	UART0_FBRD = 0x2C;
	
	//8bit word length,no parity bit,one stop bit,FIFOs enable
	UART0_LCRH = (UART0_LCRH & 0xF5) | 0x70;
	
	//Enable UART
	UART0_CTL |= 0x1;
}


void gpio_init(void)
{
    RCGC_GPIO  |= 0x20;
    GPIOF_DEN  |= 0x0E; 	// Enable digital functionality for PF1, PF2, PF3 (Red, Blue, Green LEDs)
    GPIOF_DIR  |= 0x0E; 	// Configure PF1, PF2, PF3 as outputs
    GPIOF_DATA &= ~0x0E; 	// Turn off all LEDs
}

void i2c_init(void)
{
    // Initialization for I2C Module
    RCGC_GPIO   |= 0x01;
    GPIOA_DEN        |= 0xC0;               // Enabling digital functionality for PA6 & PA7
    GPIOA_AFSEL |= 0xC0;                    // Configuring PA6 & PA7 as I2C1
    GPIOA_PCTL    |= 0x33000000;            // PA6 as I2C1-SCL and PA7 as I2C1-SDA
    GPIOA_OD        |= 0x80;                // PA7(SDA) as open drain
    RCGC_I2C        |= 0x02;                // Enabling clock for I2C-1
    Delay(10);
    I2C_CONFIG     |= 0x10;                    // Configuring it as Master 
    /*
    (TIME_PERIOD) = SYS_CLK_FREQ/(2*(SCL_LP + SCL_HP) * SCK_CLK) - 1
    TIME_PERIOD = 16,000,000/(2(6+4)*100000) - 1 = 7
    */
    I2C_TIME_PERIOD |= 0x7;                    // Setting I2C-1 clock frequency equal to 100kbps
}

void I2C_Send_Data(unsigned char Slave_addr, unsigned char Reg_addr, unsigned char Data)
{
    // Wait for the master to become idle
    while(I2C_STATUS & 0x01)
    { };
    
    // Configure the slave address for send operation
    I2C_SLAVE_ADDR = (Slave_addr << 1);                

    // Configure the register to be written
    I2C_DATA = Reg_addr;    

    // Configure the Burst-send start command
    I2C_CONTROL = 0x3;

    // Wait until master is done 
    while(I2C_STATUS & 0x01)
    { };

    // Configure the register to be written
    I2C_DATA = Data;

    // Configure the Burst-send continue command
    I2C_CONTROL = 0x1;

    // Wait until master is done 
    while(I2C_STATUS & 0x01)
    { };

    // Configure the Burst-send finish command
    I2C_CONTROL = 0x5;

    // Wait until master is done 
    while(I2C_STATUS & 0x01)
    { };

}

void MPU_Init(void) 
{
    I2C_Send_Data(0x69, PWR_MGMT_1,  0x0);            // Wake up the MPU-6050
    I2C_Send_Data(0x69, ACCEL_CONFIG, 0x0);           // Set Accelerometer range to 2g
}

unsigned char I2C_Receive_Data(unsigned char Slave_addr, unsigned char Reg_addr)
{
    unsigned char data = 0;

    // Wait for the master to become idle
    while(I2C_STATUS & 0x01)
    { };
    
    // Configure the slave address for write operation
    I2C_SLAVE_ADDR = (Slave_addr << 1);

    // Configure the register address to be read
    I2C_DATA = Reg_addr;

    // Configure the Single send command
    I2C_CONTROL = 0x7;

    // Wait until master is done 
    while(I2C_STATUS & 0x01)
    { };

    // Configure the slave address for receive operation
    I2C_SLAVE_ADDR = ((Slave_addr << 1) | 0x01);

    // Configure the Single receive command
    I2C_CONTROL = 0x7;

    // Wait until master is done 
    while(I2C_STATUS & 0x01)
    { };

    // Read the data received
    data = I2C_DATA;
    
    return data;
}

void MPU_Data_Out(void)
{
    int i;
    for (i=0; i<6; i++)
    {
        ACCEL_data[i] = I2C_Receive_Data(0x69, 0x3B + i);    // {ACCEL_XOUT_H, ACCEL_XOUT_L, ACCEL_YOUT_H, ACCEL_YOUT_L}
    }
}

void UART0Tx(unsigned char data)
{
	while((UART0_FR & UART_FR_TX_FF)!=0);
	UART0_DR=data;
}



void UARTRxString(char *pt, unsigned short max)
{
	unsigned short i = 0;
	unsigned int timeout = 0;
	while ((i < max) && (timeout < 500000))
	{
		if((UART2_FR & UART_FR_RX_FE)==0) {
			pt[i] = ((unsigned char)(UART2_DR & 0xFF));
			UART0Tx(pt[i]); // Showing on UART0
			timeout = 0;
			i++;
		} 
		else {
			timeout++;
		}
	}
	pt[i] = '\0';
}

void UARTTxString(char *pt)
{
	int i = 0;
	while (pt[i] != '\0')
	{
		while((UART2_FR & UART_FR_TX_FF)!=0);
		UART2_DR=pt[i];
		i++;
	}
}

void ConnectToWiFi(char *ssid, char *password) {
    UARTTxString("AT+CWJAP=\"");
    UARTTxString(ssid);
    UARTTxString("\",\"");
    UARTTxString(password);
    UARTTxString("\"\r\n");
}

void WaitForOK(char *string, unsigned short max)
{
	while (strcmp(string, "\r\nOK\r\n")) {
		UARTRxString(string, max); // Wait for OK
	}
}

void Check_Direction(char * str)
{
    short ACCEL_X = (ACCEL_data[0] << 8) | ACCEL_data[1];
    short ACCEL_Y = (ACCEL_data[2] << 8) | ACCEL_data[3];

    GPIOF_DATA &= ~0x0E; // Turn off all LEDs initially

    if (ACCEL_X > 10000) {
		GPIOF_DATA |= 0x0E; // White LED (Tilt Forward)
		UARTTxString("AT+CIPSEND=1,1\r\n"); 
		UARTRxString(str,64);		// Waiting for response
		UARTTxString("F");
    } else if (ACCEL_X < -10000) {
		GPIOF_DATA |= 0x08; // Green LED (Tilt Backward)
		UARTTxString("AT+CIPSEND=1,1\r\n"); 
		UARTRxString(str,64);		
		UARTTxString("B");
    } else if (ACCEL_Y > 10000) {
		GPIOF_DATA |= 0x04; // Blue LED (Tilt Right)
		UARTTxString("AT+CIPSEND=1,1\r\n"); 
		UARTRxString(str,64);		// Waiting for response
		UARTTxString("R");
    } else if (ACCEL_Y < -10000) {
		GPIOF_DATA |= 0x02; // Red LED (Tilt Left)
		UARTTxString("AT+CIPSEND=1,1\r\n"); 
		UARTRxString(str,64);		// Waiting for response
		UARTTxString("L");
    } else {
		GPIOF_DATA &= ~0x0E;
		UARTTxString("AT+CIPSEND=1,1\r\n"); 
		UARTRxString(str,64);		// Waiting for response
		UARTTxString("S");
		}
}

int main(void)
{
    int i = 0;
	char string[65];

	UART2Init();
	UART0Init();
    i2c_init();
    gpio_init();
    MPU_Init();
	
	UARTTxString("AT\r\n"); // Check connection
	UARTRxString(string, 64); // Fetch response
	UARTTxString("AT+CWMODE=1\r\n"); // Set to Station Mode
	UARTRxString(string, 64);
	UARTTxString("AT+CWQAP\r\n"); // Disconnect from WiFi
	UARTRxString(string, 64);
	ConnectToWiFi("YOUR_AP_SSID","YOUR_AP_PASS"); // Replace ssid with Network name and pass with its Password
	//WaitForOK(string, 64);
	UARTTxString("AT+CIFSR\r\n"); // Obtain IP Address
	UARTRxString(string,64);
	UARTTxString("AT+CIPMUX=1\r\n"); 
	UARTRxString(string,64);
	UARTTxString("AT+CIPSERVER=1,23\r\n"); 
	UARTRxString(string,64);	
	UARTTxString("AT+CIPSTART=1,\"TCP\",\"192.168.4.1\",23\r\n");
	//WaitForOK(string, 64);  // Wait for connection acknowledgment

	while(1)
    {
        MPU_Data_Out();
        // Using Loop to make display last longer (increases stability of digits)
        for (i=0; i<100000;i++){
        Check_Direction(string); 
		}
	} 
}
