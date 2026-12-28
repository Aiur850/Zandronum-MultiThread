#pragma once

#include <bit>
#include <climits>

// A bounded speculative ACS interpreter for the start of a scheduled
// slice. Bytecode is immutable for the lifetime of a joined batch. The
// inputs contain no pointers into the GC heap. All writes stay private.
struct ACSPrefix
{
	static constexpr int LocalLimit = 8, StackLimit = 12, Budget = 48;
	const unsigned char *code;
	unsigned length, start, resume;
	int health, numLocals;
	int before[LocalLimit], after[LocalLimit], stack[StackLimit];
	unsigned executed, writes, reads;
	int depth;
	bool usedHealth;

	bool Matches(const int *locals, int count, int currentHealth) const
	{
		if (!executed || count < numLocals || (usedHealth && currentHealth != health))
			return false;
		for (unsigned bits = reads; bits; bits &= bits - 1)
		{
			const int i = std::countr_zero(bits);
			if (locals[i] != before[i]) return false;
		}
		return true;
	}

	void Evaluate()
	{
		using S = DLevelScript;
		executed = writes = reads = 0;
		depth = 0;
		usedHealth = false;
		resume = start;
		while (executed < Budget && resume < length)
		{
			unsigned p = resume;
			unsigned op = code[p++];
			if (op >= 240)
			{
				if (p == length) return;
				op = 240 + ((op - 240) << 8) + code[p++];
			}
			// Only compact operations with defined, local effects.
			// A failure cannot change the previous instruction's result.
			if (op == S::PCD_GOTO || op == S::PCD_IFGOTO || op == S::PCD_IFNOTGOTO ||
				op == S::PCD_PUSHNUMBER)
			{
				if (length - p < 4) return;
				const unsigned word = unsigned(code[p]) | (unsigned(code[p+1]) << 8) |
					(unsigned(code[p+2]) << 16) | (unsigned(code[p+3]) << 24);
				p += 4;
				if (op == S::PCD_PUSHNUMBER)
				{
					if (depth == StackLimit) return;
					stack[depth++] = int(word);
				}
				else
				{
					if (word >= length || (op != S::PCD_GOTO && !depth)) return;
					if (op == S::PCD_GOTO || (stack[--depth] != 0) == (op == S::PCD_IFGOTO))
						p = word;
				}
			}
			else if (op == S::PCD_PUSHBYTE || op == S::PCD_PUSH2BYTES)
			{
				const int n = op == S::PCD_PUSHBYTE ? 1 : 2;
				if (depth + n > StackLimit || length - p < unsigned(n)) return;
				stack[depth++] = code[p++];
				if (n == 2) stack[depth++] = code[p++];
			}
			else if (op == S::PCD_PUSHSCRIPTVAR || op == S::PCD_ASSIGNSCRIPTVAR ||
				op == S::PCD_INCSCRIPTVAR || op == S::PCD_DECSCRIPTVAR)
			{
				if (p == length || code[p] >= numLocals) return;
				const unsigned index = code[p++], bit = 1u << index;
				if (op == S::PCD_ASSIGNSCRIPTVAR)
				{
					if (!depth) return;
					after[index] = stack[--depth];
					writes |= bit;
				}
				else
				{
					const int v = writes & bit ? after[index] : before[index];
					reads |= bit & ~writes;
					if (op == S::PCD_PUSHSCRIPTVAR)
					{
						if (depth == StackLimit) return;
						stack[depth++] = v;
					}
					else
					{
						if ((op == S::PCD_INCSCRIPTVAR && v == INT_MAX) ||
							(op == S::PCD_DECSCRIPTVAR && v == INT_MIN)) return;
						after[index] = v + (op == S::PCD_INCSCRIPTVAR ? 1 : -1);
						writes |= bit;
					}
				}
			}
			else if (op == S::PCD_GETACTORPROPERTY)
			{
				if (depth < 2 || stack[depth-2] || stack[depth-1] != APROP_Health) return;
				usedHealth = true;
				stack[depth-2] = health;
				--depth;
			}
			else if (op == S::PCD_NEGATELOGICAL || op == S::PCD_DROP)
			{
				if (!depth) return;
				if (op == S::PCD_DROP) --depth;
				else stack[depth-1] = !stack[depth-1];
			}
			else
			{
				if (depth < 2) return;
				const int a = stack[depth-2], b = stack[depth-1];
				long long value;
				switch (op)
				{
				case S::PCD_ADD: value = 1LL*a + b; break;
				case S::PCD_SUBTRACT: value = 1LL*a - b; break;
				case S::PCD_MULTIPLY: value = 1LL*a * b; break;
				case S::PCD_EQ: value = a == b; break;
				case S::PCD_NE: value = a != b; break;
				case S::PCD_LT: value = a < b; break;
				case S::PCD_GT: value = a > b; break;
				case S::PCD_LE: value = a <= b; break;
				case S::PCD_GE: value = a >= b; break;
				case S::PCD_ANDBITWISE: value = a & b; break;
				case S::PCD_ORBITWISE: value = a | b; break;
				case S::PCD_EORBITWISE: value = a ^ b; break;
				default: return;
				}
				if (value < INT_MIN || value > INT_MAX) return;
				stack[depth-2] = int(value);
				--depth;
			}
			resume = p;
			++executed;
		}
	}
};
