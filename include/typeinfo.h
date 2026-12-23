/* C++ type information, for programs compiled with sh4cpp -GR */
#ifndef __TYPEINFO_H
#define __TYPEINFO_H
class type_info {
public:
	virtual ~type_info();
	int operator==(const type_info &other) const { return this == &other || !compare(other); }
	int operator!=(const type_info &other) const { return this != &other && compare(other); }
	int before(const type_info &other) const { return compare(other) < 0; }
	const char *name() const { return text + 1; } /* as Microsoft's raw_name() without the dot */
	const char *raw_name() const { return text; }
private:
	int compare(const type_info &other) const
	{
		const char *a = text, *b = other.text;
		while (*a && *a == *b)
			a++, b++;
		return *a - *b;
	}
	void *spare;
	char text[1];
	type_info(const type_info &);
	type_info &operator=(const type_info &);
};
class bad_cast {
public:
	virtual const char *what() const { return "bad cast"; }
};
#endif
