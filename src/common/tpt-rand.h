#ifndef TPT_RAND_
#define TPT_RAND_
#include "Config.h"

#include <stdint.h>
#include "Singleton.h"

class RNG : public Singleton<RNG>
{
private:
	uint64_t s[2];
	uint64_t next() // xoroshiro128+ by David Blackman and Sebastiano Vigna
	{
		auto rotl = [](uint64_t x, int k) { return (x << k) | (x >> (64 - k)); };
		const uint64_t s0 = s[0];
		uint64_t s1 = s[1];
		const uint64_t result = s0 + s1;
		s1 ^= s0;
		s[0] = rotl(s0, 55) ^ s1 ^ (s1 << 14); // a, b
		s[1] = rotl(s1, 36); // c
		return result;
	}
public:
	unsigned int operator()();
	unsigned int gen();
	int between(int lower, int upper);
	bool chance(int nominator, unsigned int denominator)
	{
		if (nominator < 0)
			return false;
		return next() % denominator < static_cast<unsigned int>(nominator);
	}
	float uniform01()
	{
		return static_cast<float>(next()&0xFFFFFFFF)/(float)0xFFFFFFFF;
	}

	RNG();
	void seed(unsigned int sd);
	// For a generator that is seeded often and used for a few numbers only: after seed(), the second number is
	// always close to 0. a and b together choose the sequence.
	void SeedWell(unsigned int a, unsigned int b);
};

extern RNG random_gen;

// Turbo mode (Simulation::TurboFrame) gives each part of the world that is updated in parallel its own
// generator: while it is set on a thread, RNG::Ref() on that thread returns it. Unset (always, outside turbo
// mode), RNG::Ref() is the one shared generator, as before.
extern thread_local RNG *tptThreadRNG;

template<>
inline RNG &Singleton<RNG>::Ref()
{
	static RNG instance;
	if (tptThreadRNG)
		return *tptThreadRNG;
	return instance;
}

#endif /* TPT_RAND_ */
