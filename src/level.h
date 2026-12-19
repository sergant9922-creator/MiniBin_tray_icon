#pragma once

// Round down to the last reached marker, with a visible minimum for any item.
constexpr int level(long long items, unsigned long long bytes, unsigned long long limit) {
    if (!items && !bytes) return 0;
    if (bytes >= limit) return 100;
    if (bytes >= limit - limit / 4) return 75;
    if (bytes >= limit - limit / 2) return 50;
    return 25;
}
static_assert(level(0,0,1024)==0 && level(1,0,1024)==25);
static_assert(level(1,511,1024)==25 && level(1,512,1024)==50);
static_assert(level(1,767,1024)==50 && level(1,768,1024)==75);
static_assert(level(1,1023,1024)==75 && level(1,1024,1024)==100);
static_assert(level(1,2048,1024)==100);

constexpr unsigned long long threshold(unsigned long long disk, unsigned percent) {
    // Round up to whole bytes without overflowing even for large volumes.
    return disk / 100 * percent + (disk % 100 * percent + 99) / 100;
}
static_assert(threshold(500ULL << 30, 5) == (25ULL << 30));
static_assert(threshold(101, 5) == 6);
static_assert(threshold(~0ULL, 100) == ~0ULL);
static_assert(level(1, 3, 5) == 50 && level(1, 4, 5) == 75);
