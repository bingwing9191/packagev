#pragma once

#include <vector>
#include "RawBitmapOutput.h"

class VpBitmapHandlerGenerator {
public:
	//	释构函数
	virtual ~VpBitmapHandlerGenerator() {};

	//	当新的媒体流被 创建时，该函数被调用，用于为该媒体流创建对应的VpRawBitmapHandler处理对象
	//	返回	:	有效队列 	-	必须设置有效队列
	//				空			-	非法值
	virtual std::vector<VpRawBitmapHandler*> makeHandler() = 0;	
};
