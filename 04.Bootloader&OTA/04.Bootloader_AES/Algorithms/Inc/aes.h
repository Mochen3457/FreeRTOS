/******************************************************************************
 * Copyright (C) 2024 EternalChip, Inc.(Gmbh) or its affiliates.
 * 
 * All Rights Reserved.
 * 
 * @file aec.h
 * 
 * @par dependencies 
 * - stdio.h
 * - stdint.h
 * 
 * @author 
 * 
 * @brief Provide the HAL APIs of Key and corresponding opetions.
 * 
 * Processing flow:
 * 
 * call directly.
 * 
 * @version V1.0 2024-12-27
 *
 * @note 1 tab == 4 spaces!
 * 
 *****************************************************************************/
 
#ifndef __AEC_H__
#define __AEC_H__

//******************************** Includes *********************************//
#include <stdio.h>
#include "string.h"
//******************************** Includes *********************************//

//******************************** Defines **********************************//




// 定义AES密钥长度的枚举
typedef enum {
    AES_KEY_LENGTH_128 = 128,
    AES_KEY_LENGTH_192 = 192,
    AES_KEY_LENGTH_256 = 256
} AES_Key_Length;
// 以bit为单位的密钥长度，只能为 128，192 和 256 三种

#define AES_KEY_LENGTH        AES_KEY_LENGTH_128

// 加解密模式
typedef enum {
    AES_MODE_ECB = 0,  // 电子密码本模式（一般模式）
    AES_MODE_CBC = 1   // 密码分组链接模式
} AES_Mode;

// 设置当前的加解密模式
#define AES_MODE AES_MODE_CBC



//******************************** Defines **********************************//

//******************************** Declaring ********************************//


/**
 * @brief 初始化 AES 加密，执行密钥扩展操作。
 * 
 * 此函数基于提供的原始密钥生成 AES 轮密钥。
 * 
 * @param[in] pKey 指向原始密钥的指针。密钥长度必须为 AES_KEY_LENGTH / 8 字节。
 * 
 * @return 无返回值。
 */
void aes_init(const void *pKey);

/**
 * @brief 加密数据。
 * 
 * 此函数对给定的明文进行 AES 加密，生成对应的密文。
 * 
 * @param[in]  pPlainText   指向明文数据的指针。数据长度为 nDataLen 字节。
 * @param[out] pCipherText  指向用于存储密文的缓冲区的指针，
 * 									长度与 pPlainText 相同。
 * @param[in]  nDataLen     数据长度，以字节为单位，
 * 							必须为 AES_KEY_LENGTH / 8 的整倍数。
 * @param[in]  pIV          	指向初始化向量的指针，
 * 								如果使用 ECB 模式，可设为 NULL。
 * 
 * @return 无返回值。
 */
void aes_encrypt(const unsigned char *pPlainText, 
					  unsigned char *pCipherText, 
				   	       unsigned int nDataLen, 
					   const unsigned char *pIV);

/**
 * @brief 解密数据。
 * 
 * 此函数对给定的密文进行 AES 解密，生成对应的明文。
 * 
 * @param[in]  pCipherText   指向密文数据的指针。数据长度为 nDataLen 字节。
 * @param[out] pPlainText    指向用于存储解密后明文的缓冲区的指针，
 * 						     长度与 pCipherText 相同。
 * @param[in]  nDataLen      数据长度，以字节为单位，
 * 						     必须为 AES_KEY_LENGTH / 8 的整倍数。
 * @param[in]  pIV           指向初始化向量的指针，
 * 						     如果使用 ECB 模式，可设为 NULL。
 * 
 * @return 无返回值。
 */
void aes_decrypt(const unsigned char *pCipherText, 
						unsigned char *pPlainText, 
							unsigned int nDataLen, 
						const unsigned char *pIV);


//******************************** Declaring ********************************//




#endif // End of __AEC_H__
