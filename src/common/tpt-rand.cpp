#include "tpt-rand.h"
#include <cstdlib>
#include <ctime>

thread_local RNG *tptThreadRNG = nullptr;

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
