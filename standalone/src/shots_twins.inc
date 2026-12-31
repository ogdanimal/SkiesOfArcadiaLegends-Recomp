    // {map, shot, object, {place}, {size}, parts}: a piece of the set drawn once more, with this place and size. parts:
    // "0+3+7-9" in the order of the walk, or nullptr = all. Only for shots somebody has looked at: which set ends too early
    // can't be calculated. A shot the game itself frames (patches/game) needs its line in shots_wide.inc too.
    // Calculated from the disc's files; the same on the three discs. Seen on a device (USA): the throne hall, the item shop.
    {2, 0x6C4DA063, 23410, {0.0f, 0.0f, 25.0f}, {1.0f, 1.0f, -1.0f}, "2"},  // me002a: living room, right
    {2, 0xE6C26BF1, 23410, {193.0f, 0.0f, 0.0f}, {-1.0f, 1.0f, 1.0f}, "2+3"},  // me002a: the same room, left, with its floor
    {4, 0x1FDBB706, 23110, {-0.4f, 0.0f, 0.0f}, {-1.0f, 1.0f, 1.0f}, nullptr},  // me004a: ship parts shop, right
    {4, 0x27ADDD87, 23310, {0.0f, 0.0f, 129.0f}, {1.0f, 1.0f, -1.0f}, "15"},  // me004a: weapon shop, left
    {4, 0xD534C57B, 23010, {191.6f, 0.0f, 0.0f}, {-1.0f, 1.0f, 1.0f}, nullptr},  // me004a: item shop, right
    {17, 0xCB7101AB, 30100, {-259.0f, 904.0f, 0.0f}, {-2.5f, 3.0f, 1.0f}, "185"},  // me017e: the bridge's window, right: the frame's edge as a wall
    {17, 0xCB7101AB, 30100, {0.0f, 988.0f, 0.3f}, {1.0f, 1.25f, 1.0f}, "185"},  // me017e: and the corner above it
    {17, 0xDDB701AD, 30100, {666.0f, 904.0f, 0.0f}, {-8.0f, 3.0f, 1.0f}, "186"},  // me017e: the same window, left: the frame's edge as a wall
    {17, 0xDDB701AD, 30100, {0.0f, 988.0f, 0.3f}, {1.0f, 1.25f, 1.0f}, "186"},  // me017e: and the corner above it
    {106, 0x16BF8450, 100, {0.0f, -0.3f, -90.18f}, {1.004f, 1.0f, -1.004f}, "24+48+53+54+59"},  // me106b: stands, left
    {230, 0x16E6016A, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left, at the end of the move
    {230, 0x21392C00, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0x2DFEDF5A, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0x4C4F6113, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0x5ADA57F3, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left, at the end of the turn
    {230, 0x94418D86, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0xAE9A2C00, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0xB34AA063, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0xCA2B8BA8, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0xEFA05458, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {230, 0xF5F97887, 100, {0.0f, -0.17f, 351.4f}, {1.002f, 1.002f, 1.0f}, nullptr},  // me230a: throne hall, left
    {253, 0xA6C311B4, 100, {0.0f, 0.0f, -90.18f}, {1.004f, 1.0f, -1.004f}, "11+48+53+54+58+59"},  // me253a: stands, left
