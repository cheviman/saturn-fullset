/**
 *    Name:         cxx.cxx
 *    Description:  The log from a C++ program (#26): a member function's and a template's lines, a constructor's
 *                  before main, and the arguments of a line below the threshold left unevaluated
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 *
 *    log.py has the lines this must send at each threshold (keep them in step). The control is the same program
 *    built at another threshold, whose text must not be this one's.
 */

#include <janus.h>

namespace {

int evaluated = 0;

int
evaluate(int value)
{
	evaluated++;

	return value;
}

class Reporter {
public:
	explicit Reporter(int id) : _id(id)
	{
		log_error("constructor %d", _id);
	}

	void
	report() const
	{
		log_warn("member %d", _id);
	}

private:
	int _id;
};

template <typename T>
void
twice(T value)
{
	log_error("template %d", static_cast<int>(value + value));
}

const Reporter global(7);

} // namespace

int
main()
{
	global.report();
	twice(21);
	twice<char>(4);
	log_trace("trace %d", evaluate(1));
	log_error("evaluated %d", evaluated);

	return 0;
}
