#include "tpt-rand.h"
#include <cstdlib>
#include <ctime>

thread_local RNG *tptThreadRNG = nullptr;

/* xoroshiro128+ by David Blackman and Sebastiano Vigna */

static inline uint64_t rotl(const uint64_t x, int k)
{
	return (x << k) | (x >> (64 - k));
}

uint64_t RNG::next()
{
	const uint64_t s0 = s[0];
	uint64_t s1 = s[1];
	const uint64_t result = s0 + s1;

	s1 ^= s0;
	s[0] = rotl(s0, 55) ^ s1 ^ (s1 << 14); // a, b
	s[1] = rotl(s1, 36); // c

	return result;
}

unsigned int RNG::gen()
{
	return next() & 0x7FFFFFFF;
}

unsigned int RNG::operator()()
{
	return next()&0xFFFFFFFF;
}

int RNG::between(int lower, int upper)
{
	unsigned int r = next();
	return static_cast<int>(r % (upper - lower + 1)) + lower;
}

bool RNG::chance(int nominator, unsigned int denominator)
{
	if (nominator < 0)
		return false;
	return next() % denominator < static_cast<unsigned int>(nominator);
}

float RNG::uniform01()
{
	return static_cast<float>(next()&0xFFFFFFFF)/(float)0xFFFFFFFF;
}

RNG::RNG()
{
	s[0] = time(NULL);
	s[1] = 614;
}

void RNG::seed(unsigned int sd)
{
	s[0] = sd;
	s[1] = sd;
}

void RNG::SeedWell(unsigned int a, unsigned int b)
{
	// splitmix64
	uint64_t x = uint64_t(a) << 32 | b;
	for (auto &state : s)
	{
		x += 0x9E3779B97F4A7C15ull;
		uint64_t z = x;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		state = z ^ (z >> 31);
	}
}

RNG random_gen;
