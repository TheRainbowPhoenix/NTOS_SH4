/* what the parts of the reader know of each other */
struct Qn { /* a name as written: A::B<int>::c */
	char *name;
	struct Sym *sym;
	struct Scope *in;     /* what stood before the last :: */
	struct Targ *targs;
	int has_targs, exact;
	struct Type *type;    /* it is a type */
	struct Type *of_type; /* A::~A, T::operator int */
	int special;          /* F_CTOR, F_DTOR, F_CONV */
	struct Type *conv;
};
struct Decl {
	struct Qn q;
	struct Type *type;
	int line;
	int bad;
};
struct Specs {
	struct Type *type;
	int flags, is_typedef, given; /* given: there was a type */
	int is_friend, thread;
	struct Class *defined;
};
void parse_name(struct Qn *q, int want);
int type_starts(void);
struct Type *parse_type_id(void);
void parse_specs(struct Specs *s, int in_class);
struct Type *parse_declarator(struct Type *base, struct Decl *d, int kind);
struct Ex *parse_expr(void);
struct Ex *parse_assign(void);
int parse_constant(void);
struct Type *use_template(struct Tmpl *t, struct Targ *a);
struct Targ *parse_targs(struct Tmpl *t);
struct Ex *default_arg(struct Sym *f, struct Param *p);
struct Sym *whole_dtor(struct Class *c);
struct Type *deleting_type(void);
struct Ex *member_pointer(struct Sym *f, struct Type *to);
int more_special(struct Sym *a, struct Sym *b);
char *type_text(struct Type *t);
struct Ex *type_info_of(struct Type *t);
char *throw_info(struct Type *t);
struct Ex *convert(struct Ex *e, struct Type *to);
void add_note(char *s);
char *ctor_key, *dtor_key, *assign_key, *conv_key;
int runtime_used, no_greater, unwinding;
struct Type *type_info_type;
struct Type *wide_type; /* of L"": what the headers call wchar_t */
