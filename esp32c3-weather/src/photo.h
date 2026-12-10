#pragma once

// 监听 PHOTO_PORT。收到一帧合法图后整屏显示，并让 photoHolding() 变为 true。
void photoPoll();
bool photoHolding();
