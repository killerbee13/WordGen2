#include "vnum.h"

#include "error.h"
#include "fda.h"
#include "interpolate.h"
#include "logger.h"

#include <kblib/kblib.h>
#include <kblib/memory.h>

#include "randutils.hpp"
#include <pcg_random.hpp>
#include <tclap/CmdLine.h>
#include <yaml-cpp/yaml.h>
static randutils::random_generator<pcg64> randgen;

#include "boost/locale.hpp"
#include "srell.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <string_view>

using std::cerr;
using std::cin;
using std::clog;
using std::cout;

using std::string;
using std::u16string;
using std::u32string;
using namespace std::string_literals;

/*
 * refParse: string -> vector<reference>
 *   class reference
 *
 * chooseFrom: grammar, node, depth, maxdepth -> word
 *   class word
 *   class grammar
 *
 * applyRE: word -> word
 *
 * listAll: grammar, node, depth, maxdepth -> list<word>
 *
 * formatWord: word, opts, formatStr -> string
 *
 * printPath: path -> string
 * readPath: string -> path
 * followPath: path -> word
 *   class path
 *
 * main:
 *   gen: grammar, node,, count, depth -> list<word>
 *   list: grammar, node, depth -> list<word>
 *
 *
 *
 * loadGrammar: YAML::Node -> grammar
 * dumpGrammar: grammar -> YAML::Node
 *
 * toBNF: grammar, node -> BNFGrammar
 * fromBNF: BNFGrammar -> grammar
 *
 */

bool test_file(std::istream& tfile, const bytecode_machine& BM) {
	std::string cTestCase;
	std::string cToken;
	while (tfile) {
		std::getline(tfile, cTestCase);
		cout << kblib::quoted(cTestCase) << '\n';
		try {
			for (auto tok : BM.to_bytes_test(cTestCase)) {
				std::getline(tfile, cToken);
				log_debug("Expect:\t", cToken);
				log_debug("Get:\t", tok);
				if (auto got = tok; cToken.empty()) {
					cerr << "Test case failed: (mode 1)"
					     << "\nCase: " << cTestCase << "\nParsed:   " << got
					     << "\nExpected: end of tokens\n";
					return false;
				} else if (cToken[0] == 'E') {
					auto code = std::stoul(cToken.substr(1));
					cerr << "Test case failed: (mode 2)"
					     << "\nCase: " << cTestCase << "\nParsed:   " << got
					     << "\nExpected: " << format_err(static_cast<ec>(code))
					     << "\n";
					return false;
				} else if (cToken != got) {
					cerr << "Test case failed: (mode 3)"
					     << "\nCase: " << cTestCase << "\nParsed:   " << got
					     << "\nExpected: " << cToken << "\n";
					return false;
				}
				// success
			}
			std::getline(tfile, cToken);
			if (!cToken.empty()) {
				cerr << "Test case failed: (mode 4)"
				     << "\nCase: " << cTestCase << "\nParsed:   end of tokens"
				     << "\nExpected: " << cToken << "\n";
				return false;
			}
			cout << "Passed.\n";
		} catch (const wordgen_error& e) {
			std::getline(tfile, cToken);
			log_debug(kblib::concat('\t', cToken));
			if (cToken.empty()) {
				cerr << "Test case failed: (mode 5)"
				     << "\nCase: " << cTestCase
				     << "\nError:    " << format_err(e.code())
				     << "\nExpected: end of tokens\n";
				cerr << "Extra information:\n"
				     << *e.l2 << '\n'
				     << *e.l3 << '\n'
				     << *e.l4 << '\n';
				return false;
			}
			if (cToken[0] != 'E') {
				cerr << "Test case failed: (mode 6)"
				     << "\nCase: " << cTestCase
				     << "\nError:    " << format_err(e.code())
				     << "\nExpected: " << cToken << "\n";
				cerr << "Extra information:\n"
				     << *e.l2 << '\n'
				     << *e.l3 << '\n'
				     << *e.l4 << '\n';
				return false;
			} else {
				auto code = std::stoul(cToken.substr(1));
				if (code != kblib::etoi(e.code())) {
					cerr << "Test case failed: (mode 7)"
					     << "\nCase: " << cTestCase
					     << "\nError:    " << format_err(e.code())
					     << "\nExpected: " << format_err(static_cast<ec>(code))
					     << "\n";
					cerr << "Extra information:\n" << e.what() << '\n';
					return false;
				}
				// success
				std::getline(tfile, cToken);
				if (!cToken.empty()) {
					std::cerr << "Malformed test file.\n" << cToken << '\n';
					return false;
				}
			}
			cout << "Passed - got expected error.\n";
		}
	}
	return true;
}

void testRE(std::istream& tfile) {
	std::string line;
	const auto flag = srell::regex_constants::dotall;
	while (tfile) {
		std::getline(tfile, line);
		try {
			srell::regex{line, flag};
		} catch (srell::regex_error& e) {
			cerr << "Regex error: " << e.code() << '\n'
			     << "Re: " << kblib::quoted(line) << '\n';
		}
	}
}

void printHelpText() {
#include "helptext.inc"
	// xd produces an array of unsigned char, so this cast is necessary to make a
	// real string out of it. char is exempt from strict aliasing so this is
	// legal, if ugly.
	std::cout << "Extended help for wordgen v" << vnum << '\n'
	          << std::string_view{reinterpret_cast<char const*>(help_text),
	                              sizeof(help_text)};
}

int main(int argc, char** argv) {
	// c_test_func();

	try {
		log_info("wordgen v", vnum);

		TCLAP::CmdLine cmd("Generate random words/sentences matching"
		                   " a context-free grammar",
		                   ' ', vnum);

		TCLAP::UnlabeledValueArg<string> file(
		    "file",
		    "The datafile to use, or 'help', which will print extended "
		    "information.",
		    true, "", "filename|help", cmd);
		TCLAP::UnlabeledValueArg<string> root("root", "Root node", true, "",
		                                      "root", cmd);
		std::vector<std::string> commands_allowed{"gen", "list", "diag", "show",
		                                          "xform"};
		TCLAP::ValuesConstraint<string> commands(commands_allowed);
		TCLAP::UnlabeledValueArg<string> command("command", "command", false,
		                                         "gen", &commands, cmd);

		TCLAP::MultiArg<string> channels("c", "channel", "print CHANNEL", false,
		                                 "CHANNEL", cmd);
		TCLAP::SwitchArg ipaMode("p", "ipa", "print IPA transcriptions (-c ipa)",
		                         cmd);
		TCLAP::SwitchArg showFreqs("f", "freqs",
		                           "print calculated frequencies (-c freq)", cmd);
		TCLAP::SwitchArg allChannels(
		    "C", "printAll",
		    "print all channels present (overrides -c, -p, -f, -V, -F)", cmd);
		TCLAP::ValueArg<int> depth(
		    "d", "depth",
		    "maximum recursion depth (defaults to 24, or equal to expansion "
		    "limit if -e is used without -d.)",
		    false, -1, "int", cmd);
		TCLAP::ValueArg<int> expansions(
		    "e", "expansions",
		    "maximum number of expansions (implies "
		    "-d equal to -e if used alone) (defaults to depth^2)",
		    false, -1, "int", cmd);
		TCLAP::SwitchArg HTMLMode("H", "html", "write output as HTML table", cmd);
		TCLAP::ValueArg<int> num("n", "num", "number of words to generate", false,
		                         1, "int", cmd);
		TCLAP::SwitchArg noVal("V", "noVal", "suppress implicit 'val' printing",
		                       cmd);
		TCLAP::SwitchArg quiet("q", "quiet", "don't print the header", cmd);
		TCLAP::SwitchArg silent("Q", "silent",
		                        "don't print anything except diagnostics", cmd);
		TCLAP::ValueArg<string> fstr("F", "fmt",
		                             "format string for printing words", false,
		                             "", "fmt_str", cmd);
		TCLAP::ValueArg<string> hfstr("", "hfmt", "format string for the header",
		                              false, "", "fmt_str", cmd);
		std::vector<std::string> loglevels_allowed{
		    "none", "err", "error", "warn", "notice", "info", "debug"};
		TCLAP::ValuesConstraint<string> loglevels(loglevels_allowed);
		TCLAP::ValueArg<string> loglevel(
		    "l", "loglevel", "Set the logging level. Defaults to 'notice'.",
		    false, "notice", &loglevels, cmd);

		TCLAP::SwitchArg listZeros("0", "listZeros",
		                           "list: include 0-frequency values. NYI", cmd);

		TCLAP::SwitchArg dumpREs("", "regex",
		                         "diag: Dump regular expressions. NYI", cmd);
		TCLAP::SwitchArg dumpNodes("", "nodes", "diag: Dump switching nodes. NYI",
		                           cmd);
		TCLAP::SwitchArg testREs(
		    "", "retest", "diag: Apply tranformations from CHANNELS to input",
		    cmd);
		TCLAP::SwitchArg EbnfExport("", "bnf",
		                            "diag: Export to EBNF (val only). NYI", cmd);
		TCLAP::MultiArg<string> testParser(
		    "", "tstr", "diag: Test template parser with file(s)", false,
		    "filename", cmd);
		TCLAP::SwitchArg dumpfmt("", "dumpfmt",
		                         "diag: Show the effective format string.", cmd);

		TCLAP::SwitchArg showPaths("P", "path", "Print paths (-c path)", cmd);
		TCLAP::SwitchArg keepHistory(
		    "K", "keepHistory",
		    "Print intermediate tranformations (may be hard to read)", cmd);
		TCLAP::ValueArg<string> KHSep("", "KHSep",
		                              "Separator between transformation stages",
		                              false, u8" → ", "string", cmd);
		TCLAP::ValueArg<string> seed("r", "seed", "Random seed", false, "",
		                             "seed", cmd);

		cmd.parse(argc, argv);

		boost::locale::generator gen;
		std::locale::global(gen(""));

		if (file.getValue() == "help") {
			printHelpText();
			return EXIT_SUCCESS;
		}

		bool noheader = quiet || silent;

		std::vector<std::string> printChannels;
		if (!noVal.getValue()) {
			printChannels.emplace_back("val");
		}
		if (ipaMode.getValue()) {
			printChannels.emplace_back("ipa");
		}
		if (showFreqs.getValue()) {
			printChannels.emplace_back("freq");
		}
		if (showPaths.getValue()) {
			printChannels.emplace_back("path");
		}
		for (const auto& c : channels) {
			printChannels.push_back(c);
		}

		randutils::seed_seq_fe128 seed_data{{0}};

		if (!seed.getValue().empty()) {
			seed_data.seed(seed.getValue().begin(), seed.getValue().end());
		} else {
			[&](auto& seed) {
				std::array<std::uint32_t, 4> data{};
				seed.param(data.begin());
				seed_data.seed(data.begin(), data.end());
			}(randutils::auto_seed_128{}.base());
		}

		set_log_level([&] {
			using namespace kblib::literals;
			switch (kblib::FNV32a(loglevel.getValue())) {
			case "none"_fnv32:
				return log_level::silent;
			case "err"_fnv32:
			case "error"_fnv32:
				return log_level::err;
			case "warn"_fnv32:
				return log_level::warn;
			case "notice"_fnv32:
				return log_level::notice;
			case "info"_fnv32:
				return log_level::info;
			case "debug"_fnv32:
				return log_level::debug;
			default:
				log_warn("Unknown log level ", kblib::quoted(loglevel.getValue()),
				         " ignored. Validation bug?");
				return get_log_level();
			}
		}());

		int cdepth = -1, cexps = -1;
		if (depth.getValue() != -1 && expansions.getValue() != -1) {
			cdepth = depth.getValue();
			cexps = expansions.getValue();
		} else if (depth.getValue() != -1) {
			cdepth = depth.getValue();
			cexps = cdepth * cdepth;
		} else if (expansions.getValue() != -1) {
			cdepth = cexps = expansions.getValue();
		} else {
			cdepth = 24;
			cexps = 576;
		}

		constexpr const std::array<char const* const, 5> files = {
		    "grammar.cpp", "loader.cpp", "word.cpp", "path.cpp", "transform.cpp",
		};
		// std::ifstream retest(file.getValue());
		// testRE(retest);
		try {
			auto gen_format = [&](const auto& format, bool header) {
				std::string out;
				if (allChannels.getValue()) {
					if (HTMLMode.getValue()) {
						out = "<tr>";
						if (header) {
							if (!noVal.getValue()) {
								out += "{val!H}"s;
							}
							out += "{%all%!H}{path!H}"s;
						} else {
							if (!noVal.getValue()) {
								out += "{val!h}"s;
							}
							out += "{%all%!h}{path!h}"s;
						}
						out += "</tr>";
					} else {
						if (!noVal.getValue()) {
							out = "{val}\t";
						}
						out += "{%all%}\t{path}";
					}
				} else if (format.empty()) {
					std::string flags;
					if (HTMLMode.getValue()) {
						out = "<tr>";
						if (header) {
							flags = "!H";
						} else {
							flags = "!h";
						}
					}
					auto base_str = std::accumulate(
					    printChannels.begin(), printChannels.end(), out,
					    [&, first = true](std::string out,
					                      const std::string& ch) mutable {
						    if (first || HTMLMode.getValue()) {
							    first = false;
							    return kblib::concat(out, '{', ch, flags, '}');
						    } else {
							    return kblib::concat(out, "\\t{", ch, flags, '}');
						    }
					    });
					if (HTMLMode.getValue()) {
						base_str += "</tr>";
					}
					return base_str;
				} else {
					if (HTMLMode.getValue()) {
						out = kblib::concat("<tr>", kblib::html_encode(format),
						                    "</tr>");
					} else {
						out = format;
					}
				}
				return out;
			};
			string fmt = gen_format(fstr.getValue(), false);
			string hfmt = gen_format(hfstr.getValue(), true);
			// cout << "Using format " << kblib::quoted(fmt) << '\n';
			if (command.getValue() == "gen"s) {
				RandomGenerator rng(seed_data);
				datafile Data{YAML::LoadFile(file.getValue()), rng};
				std::unique_ptr<node> cmdroot;
				auto rootnode = [&] {
					if (root.getValue().find('{') != std::string::npos) {

						cmdroot = std::make_unique<node>();
						auto& tmp = *cmdroot;
						tmp.name = "cmdline:" + root.getValue();
						tmp.declared_argc = 0;
						tmp.variadic = false;
						tmp.vals.emplace_back(Data.bm.to_bytes(root.getValue()));
						tmp.freqs.emplace_back();
						tmp.other_channels.emplace_back();

						return cmdroot.get();
					} else {
						return Data.find_node(root.getValue());
					}
				}();
				if (!rootnode) {
					cerr << "Could not find node named "
					     << kblib::quoted(root.getValue()) << '\n';
					cerr << "List of all nodes:\n";
					for (const auto& [name, nodes] : Data.nodes) {
						cerr << kblib::quoted(name) << '\t' << nodes.size() << '\n';
					}
					return 1;
				}

				if (HTMLMode.getValue()) {
					std::cout << "<table>";
				}
				if (!noheader) {
					std::cout << format(Data.channelNames, hfmt) << '\n';
					if (!HTMLMode.getValue()) {
						std::cout << kblib::repeat('-', 40) << '\n';
					}
				}

				for (int n = 0; n != num.getValue(); ++n) {
					try {
						int e{};
						auto w = format(
						    Data.generate(rng, counters{cdepth, cexps, &e}, *rootnode,
						                  {}, {}, keepHistory.getValue(),
						                  KHSep.getValue()),
						    fmt);
						/*auto w = format(
						    Data.transform(chooseFrom(Data, rng,
						                              counters{cdepth, cexps, &e},
						                              *node, {}, {}),
						                   keepHistory.getValue(), KHSep.getValue()),
						    fmt);*/
						if (!silent.getValue()) {
							std::cout << w << '\n';
						}
					} catch (int e) {
						cerr << "\nThrew at " << files[e / 10000] << ":" << e % 10000
						     << " while generating word #" << n + 1 << '\n';
						return 1;
					}
				}
				if (HTMLMode.getValue()) {
					std::cout << "</table>\n";
				}

			} else if (command.getValue() == "list"s) {
				RandomGenerator rng(seed_data);
				datafile Data{YAML::LoadFile(file.getValue()), rng};
				auto* node = Data.find_node(root.getValue());
				if (!node) {
					cerr << "Could not find node named "
					     << kblib::quoted(root.getValue()) << '\n';
					cerr << "List of all nodes:\n";
					for (const auto& [name, nodes] : Data.nodes) {
						cerr << kblib::quoted(name) << '\t' << nodes.size() << '\n';
					}
					return 1;
				}

				if (HTMLMode.getValue()) {
					std::cout << "<table>";
				}
				if (!noheader) {
					std::cout << format(Data.channelNames, hfmt) << '\n';
					if (!HTMLMode.getValue()) {
						std::cout << kblib::repeat('-', 40) << '\n';
					}
				}

				int e{};
				for (auto word : enumerate(Data, counters{cdepth, cexps, &e}, *node,
				                           {}, {}, listZeros.getValue())) {
					auto w = format(Data.transform(word, keepHistory.getValue(),
					                               KHSep.getValue()),
					                fmt);
					if (!silent.getValue()) {
						std::cout << w << '\n';
					}
					e = 0;
				}
				if (HTMLMode.getValue()) {
					std::cout << "</table>\n";
				}

			} else if (command.getValue() == "diag"s) {
				RandomGenerator rng;
				bytecode_machine BM(nullptr, rng);
				if (auto& tests = testParser.getValue(); !tests.empty()) {
					for (auto& t : tests) {
						try {
							std::ifstream tfile(t);
							if (!tfile) {
								cerr << "Could not open file " << std::quoted(t)
								     << '\n';
							}
							tfile.exceptions(std::ios_base::badbit);
							if (!test_file(tfile, BM)) {
								cout << "Test failure, stopping.\n";
								break;
							}
							cout << "All tests passed.\n";
						} catch (std::ios_base::failure& e) {
							cerr << "Error: " << e.what() << '\n'
							     << "While reading test file: " << std::quoted(t)
							     << "\nContinuing...\n";
						}
					}
				} else if (testREs.getValue()) {
					std::ifstream re_file(file.getValue());
					std::string regex;
					while (re_file >> kblib::get_line(regex)) {
						srell::u8regex re(regex);
					}
				} else if (dumpfmt.getValue()) {
					cout << std::quoted(hfmt) << '\n';
					cout << std::quoted(fmt) << '\n';
				} else {
					cout << "d: " << cdepth << " e: " << cexps
					     << " n: " << num.getValue() << '\n';
				}
			} else {
				cerr << "unknown command\n";
			}
		} catch (const YAML::BadFile& e) {
			cerr << "Bad input file.\n"
			     << e.what() << "\nAt " << e.mark.pos << ", " << e.mark.line << ':'
			     << e.mark.column << '\n';
		} catch (wordgen_error& e) {
			cerr << *e.l1 << *e.l2 << *e.l3 << *e.l4;
		} catch (int e) {
			cerr << "\nThrew at " << files[e / 10000] << ":" << e % 10000
			     << " while loading grammar\n";
			return 1;
		}
	} catch (TCLAP::ArgException& e) {
		cerr << "error: " << e.error() << " for arg " << e.argId() << '\n';
		return 1;
	}
}
