#include "expressions.h"
#include "interpolate.h"

class TString {
 public:
	virtual auto eval(const datafile& data, eval_context ctx) -> arg_t = 0;

	virtual ~TString() = default;
};

class literal_text : public TString {
 public:
	literal_text() = default;
	literal_text(std::string in) : contents(std::move(in)) {}

	auto eval([[maybe_unused]] const datafile& data,
	          [[maybe_unused]] eval_context ctx) -> arg_t override {
		return contents;
	}

 private:
	std::string contents;
};

class node_ref : public TString {
 public:
	auto eval(const datafile& data, eval_context ctx) -> arg_t override {}
};

class arg_expr : public TString {
 public:
	auto eval(const datafile& data, eval_context ctx) -> arg_t override {}
};

class sarg_expr : public TString {
 public:
	auto eval(const datafile& data, eval_context ctx) -> arg_t override {}
};

class func_expr : public TString {
 public:
	auto eval(const datafile& data, eval_context ctx) -> arg_t override {}
};

// auto parse_node_ref(const datafile& data, std::string_view tstr)
//    -> std::unique_ptr<node_ref> {}

auto parse(const datafile& data, std::string_view tstr)
    -> std::unique_ptr<TString> {
	if (tstr.empty()) {
		return std::make_unique<literal_text>();
	} else {
		switch (tstr[0]) {
		case '{':
			if (tstr.size() > 1 and tstr[1] != '{') {
				// literal text
			} else {
				// node_ref
			}
		case '<':

		default:
			return nullptr;
		}
	}
}
