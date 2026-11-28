/**
 *    Name:         string.cxx
 *    Description:  std::string and std::wstring on Janus (#240) with -fno-exceptions -fno-rtti, whose members
 *                  <string> declares extern templates and libjanus's c++-string.cxx instantiates without
 *                  exceptions, checked against the standard ([basic.string]). The results go out through printf
 *                  over the master's SCI; cxx_new.py reads them, and reads the map, which must hold none of the
 *                  exception runtime.
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built twice (CMakeLists.txt). The control, cxx_new_string_libstdcxx, is the same program linked with -lstdc++
 *    ahead of libjanus: ld takes the members from libstdc++'s string-inst.o and wstring-inst.o, built with
 *    exceptions, as every program did before #240 (and, read before libjanus, libstdc++'s operator new and
 *    std::terminate too), so its map must show libsupc++'s exception runtime and libgcc's unwinder, and it must
 *    write the same lines: both are the same templates.
 */

#include <cstdio>
#include <string>

#include <janus.h>

// What is written: cxx_new.py expects these same bytes (keep them in step).
//   master: "ok string", "ok wstring", "main returns", a line each
// The control writes the same lines. A failing check writes "FAIL string: <what>" or "FAIL wstring: <what>".

// A length past the string's own buffer, so the characters go to the heap through operator new: libstdc++'s
// buffer holds 15 / sizeof(CharT) characters (_S_local_capacity, bits/basic_string.h): 15 chars, 3 wchar_t
// (4 bytes on sh2eb-elf, __SIZEOF_WCHAR_T__).
#define SSO_PAST		100

// "LEFT" and " SATURN" joined ([string.op.append]): 4 and 7 characters.
#define JOINED_LENGTH		11

// Where "SAT" starts in "LEFT SATURN" ([string.find]), and its length.
#define FIND_AT			5
#define FIND_LENGTH		3

static bool
check_string(void)
{
	std::string s = "LEFT";
	s += " SATURN";

	if (s != "LEFT SATURN")
	{
		printf("FAIL string: append\n");
		return false;
	}

	if (s.size() != JOINED_LENGTH)
	{
		printf("FAIL string: size\n");
		return false;
	}

	if (s.find("SAT") != FIND_AT)
	{
		printf("FAIL string: find\n");
		return false;
	}

	if (s.substr(FIND_AT, FIND_LENGTH) != "SAT")
	{
		printf("FAIL string: substr\n");
		return false;
	}

	if (s.compare("LEFT SATURN") != 0)
	{
		printf("FAIL string: compare\n");
		return false;
	}

	std::string t(SSO_PAST, 'x');
	t.append(s);

	if (t.size() != SSO_PAST + JOINED_LENGTH)
	{
		printf("FAIL string: heap size\n");
		return false;
	}

	if (t.back() != 'N')
	{
		printf("FAIL string: heap back\n");
		return false;
	}

	if (t[0] != 'x')
	{
		printf("FAIL string: heap front\n");
		return false;
	}

	std::string u = "<" + s + ">";

	if (u != "<LEFT SATURN>")
	{
		printf("FAIL string: concat\n");
		return false;
	}

	u.insert(1, "*");

	if (u != "<*LEFT SATURN>")
	{
		printf("FAIL string: insert\n");
		return false;
	}

	u.erase(1, 1);
	u.replace(1, 4, "RIGHT");

	if (u != "<RIGHT SATURN>")
	{
		printf("FAIL string: replace\n");
		return false;
	}

	return true;
}

static bool
check_wstring(void)
{
	std::wstring s = L"LEFT";
	s += L" SATURN";

	if (s != L"LEFT SATURN")
	{
		printf("FAIL wstring: append\n");
		return false;
	}

	if (s.size() != JOINED_LENGTH)
	{
		printf("FAIL wstring: size\n");
		return false;
	}

	if (s.find(L"SAT") != FIND_AT)
	{
		printf("FAIL wstring: find\n");
		return false;
	}

	if (s.substr(FIND_AT, FIND_LENGTH) != L"SAT")
	{
		printf("FAIL wstring: substr\n");
		return false;
	}

	if (s.compare(L"LEFT SATURN") != 0)
	{
		printf("FAIL wstring: compare\n");
		return false;
	}

	std::wstring t(SSO_PAST, L'x');
	t.append(s);

	if (t.size() != SSO_PAST + JOINED_LENGTH)
	{
		printf("FAIL wstring: heap size\n");
		return false;
	}

	if (t.back() != L'N')
	{
		printf("FAIL wstring: heap back\n");
		return false;
	}

	if (t[0] != L'x')
	{
		printf("FAIL wstring: heap front\n");
		return false;
	}

	std::wstring u = L"<" + s + L">";

	if (u != L"<LEFT SATURN>")
	{
		printf("FAIL wstring: concat\n");
		return false;
	}

	u.insert(1, L"*");

	if (u != L"<*LEFT SATURN>")
	{
		printf("FAIL wstring: insert\n");
		return false;
	}

	u.erase(1, 1);
	u.replace(1, 4, L"RIGHT");

	if (u != L"<RIGHT SATURN>")
	{
		printf("FAIL wstring: replace\n");
		return false;
	}

	return true;
}

int
main(void)
{
	if (check_string())
	{
		printf("ok string\n");
	}

	if (check_wstring())
	{
		printf("ok wstring\n");
	}

	printf("main returns\n");

	return 0;
}
