/**
 *    Name:         c++-string.cxx
 *    Description:  libstdc++'s explicit instantiations of std::string and std::wstring, compiled without
 *                  exceptions (#240), so a program that uses them links neither __cxa_throw nor the personality
 *                  routine nor libgcc's unwinder.
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Why (#240): <string> declares basic_string<char> and basic_string<wchar_t> extern templates
 *    (bits/basic_string.tcc; for C++20 and later only _M_replace_cold), so a program doesn't instantiate their
 *    members and ld takes them from libstdc++'s string-inst.o and wstring-inst.o. Those are built with
 *    exceptions and catch and rethrow inside (__cxa_begin_catch, __cxa_end_catch, __cxa_rethrow,
 *    __gxx_personality_v0, _Unwind_Resume, typeinfo for __cxxabiv1::__forced_unwind), which took libsupc++'s eh_*.o
 *    and libgcc's unwind-dw2.o and unwind-dw2-fde.o into every program with a std::string (sdk/tests/cxx_runtime,
 *    about 22 KB). A program can't turn the extern template off: c++config.h defines _GLIBCXX_EXTERN_TEMPLATE 1
 *    with no #ifndef.
 *
 *    What: the same explicit instantiation definitions, from the same headers, compiled with libjanus's
 *    -fno-exceptions: libstdc++'s __try and __catch become if (true) and if (false), and nothing catches or
 *    rethrows. What would throw calls std::__throw_*, which c++-runtime.cxx gives and which ends in std::terminate,
 *    as it already did: an exception from these members could never reach a program's handler, because
 *    c++-runtime.cxx's std::__throw_* and operator new don't throw (#193).
 *
 *    How it gets in before libstdc++: a program's own objects come before janus-main-c++.specs' group, and
 *    libjanus comes before -lstdc++ in it, so a member the program calls is still undefined when ld reads libjanus,
 *    and ld takes this object; when it reads libstdc++ the members are defined, and string-inst.o stays out. They
 *    are weak (an explicit instantiation's members go in COMDAT groups), so a program's own instantiation of an
 *    inline member and these don't collide. --gc-sections drops what a program doesn't call (-ffunction-sections).
 *
 *    The set is every global symbol of string-inst.o and wstring-inst.o, 203 each (sh2eb-elf-nm of GCC 14.3.0's
 *    libstdc++.a): if one were left out and a program called it, ld would take libstdc++'s object for it, and the
 *    exception runtime with it. libstdc++ compiles them as C++11 with _GLIBCXX_DEFINING_STRING_INSTANTIATIONS,
 *    which turns some members into the forms a C++11 or C++14 program calls (basic_string(const C *, const A &)
 *    and basic_string(size_type, C, const A &) as plain constructors, _M_construct_aux_2, insert(iterator,
 *    initializer_list)); here it is defined the same way, so a program of any standard finds them. Compiled as
 *    C++17, the set also has lt4-string-inst.o's 14 string_view members, which libstdc++ builds apart (they bring
 *    no exception runtime: their copies here are weak and change nothing). Two of the 406 aren't here:
 *    char_traits<char>::compare and char_traits<wchar_t>::compare, inline functions libstdc++'s build left out of
 *    line and this one inlines; a program that calls one out of line emits its own copy, so no reference to them
 *    is ever left for ld to take string-inst.o for.
 */

// libstdc++'s src/c++11/string-inst.cc defines it before <string>: it makes basic_string.h declare the members
// the library must export in the form older standards call them.
#define _GLIBCXX_DEFINING_STRING_INSTANTIATIONS	1

#include <string>

using janus_string = std::basic_string<char>;
using janus_wstring = std::basic_string<wchar_t>;

// std::string: the class's members, then the member templates and operators string-inst.o also defines (a class's
// explicit instantiation doesn't instantiate its member templates).
template class std::basic_string<char>;
template janus_string std::operator+(const char *, const janus_string &);
template janus_string std::operator+(char, const janus_string &);
template janus_string std::operator+(const janus_string &, const janus_string &);
template void janus_string::_M_construct(janus_string::iterator, janus_string::iterator, std::forward_iterator_tag);
template void janus_string::_M_construct(janus_string::const_iterator, janus_string::const_iterator,
	std::forward_iterator_tag);
template void janus_string::_M_construct(char *, char *, std::forward_iterator_tag);
template void janus_string::_M_construct(const char *, const char *, std::forward_iterator_tag);
template janus_string::basic_string(char *, char *, const std::allocator<char> &);
template janus_string::basic_string(const char *, const char *, const std::allocator<char> &);
template janus_string::basic_string(janus_string::iterator, janus_string::iterator, const std::allocator<char> &);
template bool __gnu_cxx::operator==(const janus_string::iterator &, const janus_string::iterator &);
template bool __gnu_cxx::operator==(const janus_string::const_iterator &, const janus_string::const_iterator &);

// std::wstring: the same for wchar_t (wstring-inst.o).
template class std::basic_string<wchar_t>;
template janus_wstring std::operator+(const wchar_t *, const janus_wstring &);
template janus_wstring std::operator+(wchar_t, const janus_wstring &);
template janus_wstring std::operator+(const janus_wstring &, const janus_wstring &);
template void janus_wstring::_M_construct(janus_wstring::iterator, janus_wstring::iterator,
	std::forward_iterator_tag);
template void janus_wstring::_M_construct(janus_wstring::const_iterator, janus_wstring::const_iterator,
	std::forward_iterator_tag);
template void janus_wstring::_M_construct(wchar_t *, wchar_t *, std::forward_iterator_tag);
template void janus_wstring::_M_construct(const wchar_t *, const wchar_t *, std::forward_iterator_tag);
template janus_wstring::basic_string(wchar_t *, wchar_t *, const std::allocator<wchar_t> &);
template janus_wstring::basic_string(const wchar_t *, const wchar_t *, const std::allocator<wchar_t> &);
template janus_wstring::basic_string(janus_wstring::iterator, janus_wstring::iterator,
	const std::allocator<wchar_t> &);
template bool __gnu_cxx::operator==(const janus_wstring::iterator &, const janus_wstring::iterator &);
template bool __gnu_cxx::operator==(const janus_wstring::const_iterator &, const janus_wstring::const_iterator &);
