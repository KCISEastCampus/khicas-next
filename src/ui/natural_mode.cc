#include "giacPCH.h"
#include <fxcg/display.h>
#include <fxcg/keyboard.h>
#include <fxcg/system.h>
#include <string.h>
#include "main.h"
#include "console.h"
#include "graphicsProvider.hpp"
#include "parametric_display.h"

namespace {
  using namespace giac;

  enum {
    ScientificExponent = 127,
    Fraction,
    Power,
    Root,
    Integral,
    DefiniteIntegral,
    NthRoot,
    LogBase,
    Ln,
    Log10,
    Exp,
    TenPower,
    Abs,
    Sin,
    Cos,
    Tan,
    Asin,
    Acos,
    Atan,
    Sinh,
    Cosh,
    Tanh,
    Asinh,
    Acosh,
    Atanh,
    Derivative,
    HigherDerivative,
    DerivativeAt,
    Limit,
    Ans,
    Pi,
    Euler,
    Infinity,
    Theta
  };

  enum Operation {
    Calculate,
    Simplify,
    Expand,
    Factor,
    SolveX,
    SolveY,
    SolveT,
    SolveSystem,
    CartToPolar,
    CartToParam,
    PolarToCart,
    PolarToParam,
    ParamToCart,
    ParamToPolar
  };

  const char * operation_title(Operation operation) {
    static const char * const titles[] = {
        "Natural | Input",
        "Simplify | EXE",
        "Expand | EXE",
        "Factor | EXE",
        "Solve for x | EXE",
        "Solve for y | EXE",
        "Solve for t | EXE",
        "System x, y | separate with comma",
        "Cartesian to polar | x, y to r, theta",
        "Cartesian to parametric | x, y to t",
        "Polar to Cartesian | r, theta to x, y",
        "Polar to parametric | r, theta to t",
        "Parametric to Cartesian | x(t), y(t)",
        "Parametric to polar | x(t), y(t)",
    };
    return titles[operation];
  }
  constexpr int max_entries = 120;
  constexpr int max_depth = 8;
  constexpr int max_derivative_order = 16;

  // Slot lists own their entries. Index zero terminates a list and also owns the root slot.
  struct Entry {
    unsigned char code, next, slot[4];
  };

  struct Field {
    unsigned char owner, index;
  };

  int slot_count(int code) {
    switch (code) {
    case Root:
      return 1;
    case Fraction:
    case Power:
    case Integral:
    case NthRoot:
    case LogBase:
    case Derivative:
      return 2;
    case HigherDerivative:
    case DerivativeAt:
    case Limit:
      return 3;
    case DefiniteIntegral:
      return 4;
    default:
      return code >= Ln && code <= Atanh ? 1 : 0;
    }
  }

  const unary_function_ptr * template_operator(int code) {
    static const unary_function_ptr * const * const operators[] = {
        &at_division, &at_pow,   &at_sqrt,  &at_integrate, &at_integrate, &at_NTHROOT, &at_logb,
        &at_ln,       &at_log10, &at_exp,   &at_alog10,    &at_abs,       &at_sin,     &at_cos,
        &at_tan,      &at_asin,  &at_acos,  &at_atan,      &at_sinh,      &at_cosh,    &at_tanh,
        &at_asinh,    &at_acosh, &at_atanh, &at_derive,    &at_derive,    &at_derive,  &at_limit,
    };
    static_assert(sizeof(operators) / sizeof(*operators) == Limit - Fraction + 1,
                  "Every template needs a CAS operator");
    return *operators[code - Fraction];
  }

  bool derivative_template(int code) {
    return code >= Derivative && code <= DerivativeAt;
  }

  bool variable_slot(int code, int index) {
    return index == 1 && (code == Integral || code == DefiniteIntegral || code == Limit ||
                          derivative_template(code));
  }

  bool derivative_order(int code, int index) {
    return code == HigherDerivative && index == 2;
  }

  gen derivative_preview(int code, const vecteur & args, const gen & repeated_field) {
    gen numerator = string2gen("d", false);
    gen variable = args[1];
    if (code == HigherDerivative) {
      numerator = symb_pow(numerator, args[2]);
      variable = symb_pow(variable, repeated_field);
    }
    gen denominator(makevecteur(string2gen("d", false), variable), _PRINT__VECT);
    vecteur display = makevecteur(symbolic(at_division, makesequence(numerator, denominator)),
                                  string2gen("(", false), args[0], string2gen(")", false));
    if (code == DerivativeAt) {
      display.push_back(string2gen(" | ", false));
      display.push_back(symbolic(at_equal, makesequence(repeated_field, args[2])));
    }
    return gen(display, _PRINT__VECT);
  }

  gen template_expression(int code, vecteur & arguments, bool preview) {
    if (preview && (code == Exp || code == TenPower)) {
      gen base = code == Exp ? string2gen("e", false) : gen(10);
      return symbolic(at_pow, makesequence(base, arguments.front()));
    }
    // The log base is shown and entered first. Giac expects it last.
    if (code == LogBase)
      swapgen(arguments[0], arguments[1]);
    if (code == DerivativeAt)
      arguments[2] = symb_equal(arguments[1], arguments[2]);
    return symbolic(template_operator(code),
                    arguments.size() == 1 ? arguments.front() : gen(arguments, _SEQ__VECT));
  }

  gen constant(int code, bool preview) {
    if (code == Pi)
      return cst_pi;
    if (code == Euler)
      return preview ? string2gen("e", false) : gen(symbolic(at_exp, 1));
    if (code == Infinity)
      return plus_inf;
    if (code == Theta)
      return preview ? string2gen("theta", false) : gen(identificateur("theta"));
    return preview ? string2gen("Ans", false) : gen(symbolic(at_ans, -1));
  }

  int key_template(int key) {
    static const unsigned short keys[] = {
        KEY_CHAR_LN,  KEY_CHAR_LOG, KEY_CHAR_EXPN, KEY_CHAR_EXPN10, KEY_CHAR_VALR, KEY_CHAR_SIN,
        KEY_CHAR_COS, KEY_CHAR_TAN, KEY_CHAR_ASIN, KEY_CHAR_ACOS,   KEY_CHAR_ATAN,
    };
    for (unsigned i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
      if (key == keys[i])
        return Ln + i;
    }
    return 0;
  }

  bool digit(int code) {
    return code >= '0' && code <= '9';
  }

  bool letter(int code) {
    return (code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z');
  }

  bool separator(int code) {
    return code == '=' || code == ',';
  }

  bool starts_factor(int code) {
    return code == '(' || letter(code) || (code >= Fraction && code <= Theta);
  }

  int precedence(int code) {
    if (code == '+' || code == '-')
      return 1;
    if (code == '*' || code == '/')
      return 2;
    return 0;
  }

  class Draft {
    Entry entries[max_entries + 1] = {};
    Field path[max_depth + 1] = {};
    int depth = 0;
    unsigned char right = 0;
    const char * error_message = nullptr;

    unsigned char & head() {
      const Field field = path[depth];
      return entries[field.owner].slot[field.index];
    }

    unsigned char * before(unsigned char target) {
      unsigned char * link = &head();
      while (*link != target)
        link = &entries[*link].next;
      return link;
    }

    unsigned char allocate(int code) {
      for (int i = 1; i <= max_entries; ++i) {
        if (!entries[i].code) {
          entries[i] = {};
          entries[i].code = code;
          return i;
        }
      }
      error_message = "Expression is full";
      return 0;
    }

    void release(unsigned char entry) {
      for (int i = 0; i < slot_count(entries[entry].code); ++i) {
        unsigned char child = entries[entry].slot[i];
        while (child) {
          const unsigned char next = entries[child].next;
          release(child);
          child = next;
        }
      }
      entries[entry] = {};
    }

    void enter(unsigned char owner, int index, bool at_end = false) {
      ++depth;
      path[depth] = {owner, static_cast<unsigned char>(index)};
      right = at_end ? 0 : head();
    }

    bool set_error(const char * message) {
      error_message = message;
      return false;
    }

    unsigned char * previous_link(unsigned char target) {
      unsigned char * link = &head();
      while (*link != target && entries[*link].next != target)
        link = &entries[*link].next;
      return link;
    }

    // Capture the last atom without pulling in an operator or changing precedence.
    unsigned char * preceding_atom() {
      unsigned char * link = previous_link(right);
      const int code = entries[*link].code;
      if (*link == right || precedence(code) || separator(code) || code == '(')
        return before(right);
      if (code == ')') {
        int nesting = 1;
        while (link != &head()) {
          link = previous_link(*link);
          const int prior = entries[*link].code;
          nesting += (prior == ')') - (prior == '(');
          if (!nesting)
            return link;
        }
        return before(right);
      }
      if (digit(code) || code == '.' || code == ScientificExponent) {
        while (link != &head()) {
          unsigned char * prior = previous_link(*link);
          const int character = entries[*prior].code;
          if ((character == '+' || character == '-') && prior != &head()) {
            prior = previous_link(*prior);
            if (entries[*prior].code != ScientificExponent)
              break;
          } else if (!digit(character) && character != '.' && character != ScientificExponent) {
            break;
          }
          link = prior;
        }
      }
      return link;
    }

    int template_depth(unsigned char first, unsigned char end = 0) const {
      int height = 0;
      for (; first != end; first = entries[first].next) {
        const Entry & item = entries[first];
        for (int i = 0; i < slot_count(item.code); ++i)
          height = giacmax(height, 1 + template_depth(item.slot[i]));
      }
      return height;
    }

    bool parse_expression(unsigned char & entry, int minimum, int nesting, gen & result) {
      if (!entry)
        return set_error("Fill the empty field");
      if (nesting > max_depth * 3)
        return set_error("Expression is too deep");
      const int code = entries[entry].code;
      if (code == '+' || code == '-') {
        entry = entries[entry].next;
        if (!parse_expression(entry, 3, nesting + 1, result))
          return false;
        if (code == '-')
          result = symbolic(at_neg, result);
      } else if (code == '(') {
        entry = entries[entry].next;
        if (!parse_expression(entry, 1, nesting + 1, result))
          return false;
        if (!entry || entries[entry].code != ')')
          return set_error("Close the parenthesis");
        entry = entries[entry].next;
      } else if (slot_count(code)) {
        const Entry & item = entries[entry];
        if (!parse_template(item, nesting, result))
          return false;
        entry = item.next;
      } else if (code >= Ans && code <= Theta) {
        result = constant(code, false);
        entry = entries[entry].next;
      } else if (digit(code) || code == '.') {
        char number[max_entries + 1];
        int size = 0, dots = 0;
        bool has_digits = false, nonzero = false;
        while (entry && (digit(entries[entry].code) || entries[entry].code == '.')) {
          const unsigned char character = entries[entry].code;
          has_digits |= digit(character);
          nonzero |= character >= '1' && character <= '9';
          dots += character == '.';
          number[size++] = character;
          entry = entries[entry].next;
        }
        if (!has_digits || dots > 1)
          return set_error("Check the decimal number");
        if (entry && entries[entry].code == ScientificExponent) {
          number[size++] = 'e';
          entry = entries[entry].next;
          if (entry && (entries[entry].code == '+' || entries[entry].code == '-')) {
            number[size++] = entries[entry].code;
            entry = entries[entry].next;
          }
          if (!entry || !digit(entries[entry].code))
            return set_error("Enter an integer exponent after E");
          while (entry && digit(entries[entry].code)) {
            number[size++] = entries[entry].code;
            entry = entries[entry].next;
          }
        }
        number[size] = 0;
        result = gen(number, contextptr);
        if (result.type == _STRNG || is_undef(result) || is_inf(result) ||
            (nonzero && is_exactly_zero(result)))
          return set_error("Check the number");
      } else if (letter(code)) {
        char name[2] = {static_cast<char>(code), 0};
        result = gen(name, contextptr);
        entry = entries[entry].next;
      } else {
        return set_error("Enter a value at the operator");
      }
      while (entry) {
        const int op = entries[entry].code;
        // In 6 / 2(1+2), adjacency binds the denominator before explicit division.
        const bool adjacent = starts_factor(op);
        const int priority = adjacent ? 3 : precedence(op);
        if (priority < minimum)
          break;
        if (!adjacent)
          entry = entries[entry].next;
        gen operand;
        if (!parse_expression(entry, priority + 1, nesting + 1, operand))
          return false;
        if (op == '/' && is_exactly_zero(operand))
          return set_error("Denominator cannot be zero");
        const unary_function_ptr * function = op == '+'   ? at_plus
                                              : op == '-' ? at_binary_minus
                                              : op == '/' ? at_division
                                                          : at_prod;
        result = symbolic(function, makesequence(result, operand));
      }
      return true;
    }

    bool parse_template(const Entry & item, int nesting, gen & result) {
      const int count = slot_count(item.code);
      vecteur arguments;
      arguments.reserve(count);
      for (int n = 0; n < count; ++n) {
        unsigned char first = item.slot[n];
        gen argument;
        if (!parse_expression(first, 1, nesting + 1, argument))
          return false;
        if (first)
          return set_error("Check operators and parentheses");
        if (variable_slot(item.code, n) && argument.type != _IDNT)
          return set_error("Enter a variable such as x");
        if (derivative_order(item.code, n) &&
            (argument.type != _INT_ || argument.val < 1 || argument.val > max_derivative_order))
          return set_error("Enter a derivative order from 1 to 16");
        arguments.push_back(argument);
      }
      if (item.code == Fraction && is_exactly_zero(arguments[1]))
        return set_error("Denominator cannot be zero");
      if (item.code == NthRoot && is_exactly_zero(arguments[0]))
        return set_error("Root index cannot be zero");
      result = template_expression(item.code, arguments, false);
      return true;
    }

    gen layout(Field field, bool show_caret = true) const {
      const bool active =
          show_caret && field.owner == path[depth].owner && field.index == path[depth].index;
      vecteur parts;
      char text[max_entries + 1];
      int count = 0;
      unsigned char entry = entries[field.owner].slot[field.index];
      if (!entry && !active)
        return string2gen("[ ]", false);
      bool grouped_base = false;
      if (!field.index && entries[field.owner].code == Power) {
        // Parentheses in the draft already group their contents. Only group unbound operators.
        int parentheses = 0;
        for (unsigned char token = entry; token; token = entries[token].next) {
          const int code = entries[token].code;
          if (!parentheses && (code == ScientificExponent || precedence(code) ||
                               (token != entry && starts_factor(code)))) {
            grouped_base = true;
            parts.push_back(string2gen("(", false));
            break;
          }
          parentheses += (code == '(') - (code == ')');
        }
      }
      for (;;) {
        const int code = entries[entry].code;
        const bool caret = active && entry == right;
        if (count && (caret || !entry || code >= Fraction)) {
          text[count] = 0;
          parts.push_back(string2gen(text, false));
          count = 0;
        }
        if (caret)
          parts.push_back(string2gen("|", false));
        if (!entry)
          break;
        if (code < Fraction) {
          text[count++] = code == ScientificExponent ? 'E' : code;
        } else if (code >= Ans && code <= Theta) {
          parts.push_back(constant(code, true));
        } else {
          const int slots = slot_count(code);
          vecteur args;
          args.reserve(slots);
          for (int i = 0; i < slots; ++i)
            args.push_back(layout({entry, static_cast<unsigned char>(i)}, show_caret));
          if (derivative_template(code)) {
            const unsigned char repeated = code == HigherDerivative ? 2 : 1;
            const gen duplicate = code == Derivative ? gen(0) : layout({entry, repeated}, false);
            parts.push_back(derivative_preview(code, args, duplicate));
          } else {
            parts.push_back(template_expression(code, args, true));
          }
        }
        entry = entries[entry].next;
      }
      if (grouped_base)
        parts.push_back(string2gen(")", false));
      return parts.size() == 1 ? parts.front() : gen(parts, _PRINT__VECT);
    }

    bool restore_value(const gen & value, unsigned nesting = 0) {
      if (nesting > max_depth)
        return false;
      if (value.type == _FRAC) {
        return insert_template(Fraction, 0, false) && restore_slot(value._FRACptr->num, nesting) &&
               restore_slot(value._FRACptr->den, nesting);
      }
      if (value.type == _IDNT) {
        if (value == cst_pi)
          return insert(Pi);
        const char * name = value._IDNTptr->id_name;
        return (name[0] && !name[1] && letter(name[0]) && insert(name[0])) ||
               (strcmp(name, "theta") == 0 && insert(Theta));
      }
      if (value.type != _SYMB) {
        if (value.type == _CPLX && value == cst_i)
          return insert('i');
        if ((value.type != _INT_ && value.type != _ZINT) || value.subtype)
          return false;
        const string text = value.print(contextptr);
        for (unsigned i = 0; i < text.size(); ++i) {
          if (!insert(text[i]))
            return false;
        }
        return true;
      }
      const symbolic & node = *value._SYMBptr;
      const unary_function_ptr & op = node.sommet;
      if (op == at_ans)
        return node.feuille == -1 && insert(Ans);
      if (op == at_neg)
        return insert('(') && insert('-') && restore_value(node.feuille, nesting + 1) &&
               insert(')');
      if (node.feuille.type == _VECT && (op == at_plus || op == at_binary_minus || op == at_prod)) {
        const vecteur & args = *node.feuille._VECTptr;
        const int sign = op == at_plus ? '+' : op == at_prod ? '*' : '-';
        if (args.size() < 2 || (sign == '-' && args.size() != 2) || !insert('('))
          return false;
        for (unsigned i = 0; i < args.size(); ++i) {
          if ((i && !insert(sign)) || !restore_value(args[i], nesting + 1))
            return false;
        }
        return insert(')');
      }
      for (int code = Fraction; code <= Limit; ++code) {
        if (code == DerivativeAt || op != template_operator(code))
          continue;
        const int count = slot_count(code);
        const gen & args = node.feuille;
        if (count == 1 && args.type != _VECT)
          return insert_template(code, 0, false) && restore_slot(args, nesting);
        if (count == 1 || args.type != _VECT || args._VECTptr->size() != count)
          continue;
        if (!insert_template(code, 0, false))
          return false;
        for (int i = 0; i < count; ++i) {
          if (!restore_slot((*args._VECTptr)[code == LogBase ? 1 - i : i], nesting))
            return false;
        }
        return true;
      }
      return false;
    }

    bool restore_slot(const gen & value, unsigned nesting) {
      if (!restore_value(value, nesting + 1))
        return false;
      move(true);
      return true;
    }

    bool read_relation(unsigned char & first, gen & result) {
      if (!parse_expression(first, 1, 0, result))
        return false;
      if (!first || entries[first].code != '=')
        return true;
      first = entries[first].next;
      gen rhs;
      if (!parse_expression(first, 1, 0, rhs))
        return false;
      result = symb_equal(result, rhs);
      return true;
    }

  public:
    const char * error() const {
      return error_message;
    }

    gen preview() const {
      return layout({0, 0});
    }

    bool empty() const {
      return !entries[0].slot[0];
    }

    bool expression(gen & result, Operation operation) {
      unsigned char first = entries[0].slot[0];
      if (!read_relation(first, result))
        return false;
      if (operation == SolveSystem || operation >= ParamToCart) {
        if (!first || entries[first].code != ',')
          return set_error("Separate the two entries with a comma");
        first = entries[first].next;
        gen second;
        if (!read_relation(first, second))
          return false;
        if (operation != SolveSystem && (is_equal(result) || is_equal(second)))
          return set_error("Enter two coordinate expressions");
        result = makevecteur(result, second);
      } else if (operation == Calculate && is_equal(result)) {
        return set_error("Choose Solve or Convert for an equation");
      }
      return !first || set_error("Check operators and parentheses");
    }

    bool restore(const gen & expression) {
      Draft candidate;
      if (!candidate.restore_value(expression))
        return set_error("Open this entry in Classic to edit it");
      *this = candidate;
      return true;
    }

    void clear() {
      memset(entries, 0, sizeof(entries));
      depth = 0;
      right = 0;
    }

    bool insert(int code) {
      const Field field = path[depth];
      const int owner = entries[field.owner].code;
      if (variable_slot(owner, field.index) && ((!letter(code) && code != Theta) || head()))
        return set_error("Enter one variable, such as x");
      if (depth && separator(code))
        return set_error("Move outside the template first");
      if (derivative_order(owner, field.index) && !digit(code))
        return set_error("Enter a derivative order from 1 to 16");
      unsigned char entry = allocate(code);
      if (!entry)
        return false;
      entries[entry].next = right;
      *before(right) = entry;
      return true;
    }

    bool insert_template(int code, int preset = 0, bool wrap_atom = true) {
      const Field field = path[depth];
      const int owner = entries[field.owner].code;
      if (variable_slot(owner, field.index))
        return set_error("Enter one variable, such as x");
      if (derivative_order(owner, field.index))
        return set_error("Enter a derivative order from 1 to 16");
      unsigned char * link =
          wrap_atom && (code == Power || code == Fraction) ? preceding_atom() : before(right);
      const unsigned char previous = *link;
      if (depth + template_depth(previous, right) >= max_depth)
        return set_error("Expression is too deep");
      const unsigned char entry = allocate(code);
      if (!entry)
        return false;
      if (preset) {
        const unsigned char digit_entry = allocate(preset);
        if (!digit_entry) {
          release(entry);
          return false;
        }
        entries[entry].slot[code == Power ? 1 : 0] = digit_entry;
      }
      if (previous != right) {
        *before(right) = 0;
        entries[entry].slot[0] = previous;
      }
      *link = entry;
      entries[entry].next = right;
      if (!(code == Power && preset && previous != right))
        enter(entry, previous != right || (code == NthRoot && preset) ? 1 : 0);
      return true;
    }

    void erase() {
      unsigned char * link = previous_link(right);
      if (*link != right) {
        release(*link);
        *link = right;
      } else if (depth) {
        move(false);
      }
    }

    void move(bool forward) {
      const Field field = path[depth];
      if (forward) {
        if (right) {
          const unsigned char entry = right;
          if (slot_count(entries[entry].code))
            enter(entry, 0);
          else
            right = entries[entry].next;
        } else if (depth && field.index + 1 < slot_count(entries[field.owner].code)) {
          ++path[depth].index;
          right = head();
        } else if (depth) {
          --depth;
          right = entries[field.owner].next;
        }
      } else if (right != head()) {
        const unsigned char previous = *previous_link(right);
        const int slots = slot_count(entries[previous].code);
        if (slots)
          enter(previous, slots - 1, true);
        else
          right = previous;
      } else if (depth && field.index) {
        --path[depth].index;
        right = 0;
      } else if (depth) {
        --depth;
        right = field.owner;
      }
    }

    void move_vertical(bool up) {
      if (!depth)
        return;
      Field & field = path[depth];
      const int code = entries[field.owner].code;
      int target = field.index;
      if (code == Fraction)
        target = up ? 0 : 1;
      else if (code == Power || code == LogBase)
        target = up ? 1 : 0;
      else if (code == NthRoot)
        target = up ? 0 : 1;
      else if (code == DefiniteIntegral)
        target = up ? 3 : 2;
      if (field.index != target) {
        field.index = target;
        right = 0;
      }
    }
  };

  struct CalculationHistory {
    const vecteur & inputs = history_in(contextptr);
    const vecteur & results = history_out(contextptr);

    int size() const {
      return giacmin(int(inputs.size()), int(results.size()));
    }

    const gen & input(int age) const {
      return inputs[inputs.size() - age];
    }

    const gen & result(int age) const {
      return results[results.size() - age];
    }
  };

  const char * store_result(const gen & result) {
    string name;
    if (inputline("Store exact result", "Variable name:", name, false) != KEY_CTRL_EXE)
      return nullptr;
    if (name.size() != 1 || !letter(name[0]))
      return "Use a single letter for the variable";
    const gen variable(name, contextptr);
    if (variable.type != _IDNT)
      return "Choose a variable such as A";
    if (eval(variable, 1, contextptr) != variable && !confirm_overwrite())
      return nullptr;
    sto(result, variable, contextptr);
    console_changed = 1;
    return "Exact result stored";
  }

  gen operation_request(Operation operation, const gen & input) {
    if (operation == Calculate)
      return input;
    if (operation >= Simplify && operation <= Factor) {
      static const unary_function_ptr * const * const functions[] = {&at_simplify, &at_expand,
                                                                     &at_factor};
      return symbolic(*functions[operation - Simplify], input);
    }
    if (operation <= SolveSystem) {
      const char * const names[] = {"x", "y", "t"};
      gen variables = operation == SolveSystem ? gen(makevecteur(x__IDNT_e, y__IDNT_e))
                                               : gen(identificateur(names[operation - SolveX]));
      return symbolic(at_solve, makesequence(input, variables));
    }
    struct Conversion {
      const unary_function_ptr * const * function;
      unsigned char from, to;
    };
    enum { Cartesian, Polar, Parametric };
    static const Conversion conversions[] = {
        {&at_cart2polar, Cartesian, Polar},      {&at_cart2param, Cartesian, Parametric},
        {&at_polar2cart, Polar, Cartesian},      {&at_polar2param, Polar, Parametric},
        {&at_param2cart, Parametric, Cartesian}, {&at_param2polar, Parametric, Polar},
    };
    const Conversion & conversion = conversions[operation - CartToPolar];
    const gen coordinates[] = {
        gen(makevecteur(x__IDNT_e, y__IDNT_e)),
        gen(makevecteur(gen(identificateur("r")), gen(identificateur("theta")))), t__IDNT_e};
    return symbolic(*conversion.function,
                    makesequence(input, coordinates[conversion.from], coordinates[conversion.to]));
  }

  gen result_display(Operation operation, const gen & request, const gen & result) {
    gen view;
    if (parametric_display_view(request, result, view))
      return view;
    if (operation >= SolveX && operation <= SolveSystem && result.type == _VECT &&
        result._VECTptr->empty())
      return string2gen("No solutions found", false);
    return result;
  }

  int choose_dimension(const char * title) {
    static const char * const sizes[] = {"1", "2", "3", "4", "5", "6", nullptr};
    return select_item(sizes, title) + 1;
  }

  gen read_cells(int rows, int columns, const char * title) {
    const gen blank = string2gen("[ ]", false);
    vecteur cells;
    cells.reserve(rows);
    for (int row = 0; row < rows; ++row)
      cells.push_back(gen(vecteur(columns, blank)));
    return edit_matrix_cells(gen(cells, _MATRIX__VECT), title);
  }

  gen matrix_request() {
    static const char * const items[] = {"New matrix",  "Determinant",   "Inverse matrix",
                                         "Dot product", "Cross product", nullptr};
    const int choice = select_item(items, "Matrix and vector");
    if (choice < 0)
      return undef;
    if (choice < 3) {
      const int rows = choose_dimension(choice == 0 ? "Rows" : "Square matrix size");
      if (!rows)
        return undef;
      const int columns = choice == 0 ? choose_dimension("Columns") : rows;
      if (!columns)
        return undef;
      const gen matrix = read_cells(rows, columns, "Matrix | F3 edit, EXE accept");
      if (choice == 0 || is_undef(matrix))
        return matrix;
      return symbolic(choice == 1 ? at_det : at_inv, matrix);
    }
    const int size = choice == 3 ? choose_dimension("Vector length") : 3;
    if (!size)
      return undef;
    const gen first = read_cells(1, size, "Vector 1 | F3 edit, EXE accept");
    if (is_undef(first))
      return undef;
    const gen second = read_cells(1, size, "Vector 2 | F3 edit, EXE accept");
    if (is_undef(second))
      return undef;
    return symbolic(choice == 3 ? at_dot : at_cross,
                    makesequence(first._VECTptr->front(), second._VECTptr->front()));
  }

  // Locate the caret in the current layout; its coordinates are relative to the equation.
  const eqwdata * find_caret(const gen & layout) {
    if (layout.type == _EQW) {
      const eqwdata & box = *layout._EQWptr;
      if (box.g.type == _STRNG && *box.g._STRNGptr == "|")
        return &box;
    } else if (layout.type == _VECT) {
      const vecteur & boxes = *layout._VECTptr;
      for (unsigned i = 0; i < boxes.size(); ++i) {
        if (const eqwdata * found = find_caret(boxes[i]))
          return found;
      }
    }
    return nullptr;
  }

  constexpr int worksheet_top = STATUS_AREA_PX + 8;
  constexpr int worksheet_bottom = LCD_HEIGHT_PX - 43;

  void draw_history(const CalculationHistory & history, int age, int bottom) {
    xcas::Equation line(0, 0, 0);
    for (; age <= history.size() && bottom > worksheet_top; ++age) {
      line.data =
          xcas::Equation_compute_size(history.result(age), line.attr, LCD_WIDTH_PX, contextptr);
      const eqwdata answer = xcas::Equation_total_size(line.data);
      if (answer.dy + 20 > bottom - worksheet_top)
        break;
      xcas::display(line, giacmin(-4, answer.dx - LCD_WIDTH_PX + 8), bottom + answer.y);
      bottom -= answer.dy + 3;
      line.data =
          xcas::Equation_compute_size(history.input(age), line.attr, LCD_WIDTH_PX, contextptr);
      const eqwdata input = xcas::Equation_total_size(line.data);
      if (input.dy > bottom - worksheet_top)
        break;
      xcas::display(line, -4, bottom + input.y);
      bottom -= input.dy + 8;
    }
  }

  bool draw_math(const gen & value, int & x, int & y, bool editing, bool first_result_frame = false,
                 const CalculationHistory * history = nullptr) {
    xcas::Equation equation(0, 0, 0);
    equation.data = xcas::Equation_compute_size(value, equation.attr, LCD_WIDTH_PX, contextptr);
    const eqwdata size = xcas::Equation_total_size(equation.data);
    const int bottom = worksheet_bottom;
    const int top =
        history && history->size() ? giacmax(worksheet_top, bottom - size.dy) : worksheet_top;
    if (history)
      draw_history(*history, 1, top - 8);
    if (editing) {
      if (const eqwdata * caret = find_caret(equation.data)) {
        const int baseline = top + size.y + size.dy;
        const int caret_top = baseline - caret->y - caret->dy;
        const int caret_bottom = baseline - caret->y;
        x = giacmin(giacmax(x, caret->x + caret->dx - LCD_WIDTH_PX + 8), caret->x);
        y = giacmin(giacmax(y, top - caret_top), bottom - caret_bottom);
      }
    }
    x = giacmax(-4, giacmin(x, size.dx - LCD_WIDTH_PX + 8));
    y = giacmin(0, giacmax(y, bottom - top - size.dy));
    const int origin = top + size.y + size.dy + y;
    xcas::display(equation, x, origin);
    // The first draw can miss inner glyphs, as in the Classic Equation viewer.
    if (first_result_frame && equation.data.type == _VECT) {
      drawRectangle(0, STATUS_AREA_PX, LCD_WIDTH_PX, LCD_HEIGHT_PX - STATUS_AREA_PX, COLOR_WHITE);
      DisplayStatusArea();
      xcas::display(equation, x, origin);
    }
    return size.dy > bottom - top;
  }
} // namespace

void natural_mode() {
  using namespace giac;
  Draft draft, last_draft, parked_draft;
  CalculationHistory history;
  gen result, presentation, approximation;
  Operation operation = Calculate, last_operation = Calculate, parked_operation = Calculate;
  int selected = 0;
  bool showing_result = false, approximate = false, first_result_frame = false;
  int x = -4, y = 0;
  const char * message = nullptr;
  const int console_mode = dconsole_mode;
  dconsole_mode = 0;
  const auto submit = [&](const gen & request) {
    gen answer;
    evaluate_cas(request, answer);
    if (is_undef(answer) || answer.type == _STRNG) {
      message = operation >= CartToPolar ? "Check the curve and use unassigned variables"
                                         : "Check values or press DEL to edit";
      return false;
    }
    result = answer;
    remember_cas_result(request, result);
    presentation = result_display(operation, request, result);
    approximation = undef;
    approximate = false;
    last_draft = draft;
    last_operation = operation;
    draft = parked_draft;
    operation = parked_operation;
    parked_draft.clear();
    parked_operation = Calculate;
    x = -4;
    y = 0;
    return true;
  };
  for (;;) {
    drawRectangle(0, STATUS_AREA_PX, LCD_WIDTH_PX, LCD_HEIGHT_PX - STATUS_AREA_PX, COLOR_WHITE);
    DefineStatusMessage(
        (char *)(showing_result ? (approximate ? "Natural | Approximate" : "Natural | CAS result")
                                : operation_title(operation)),
        1, 0, 0);
    bool result_scrolls = false;
    if (selected)
      draw_history(history, selected, worksheet_bottom);
    else if (!showing_result)
      draw_math(draft.preview(), x, y, true, false, &history);
    else if (taille(approximate ? approximation : presentation, xcas::max_prettyprint_equation) <
             xcas::max_prettyprint_equation)
      result_scrolls =
          draw_math(approximate ? approximation : presentation, x, y, false, first_result_frame);
    else
      message = "Result too large to display";
    drawRectangle(0, LCD_HEIGHT_PX - 43, LCD_WIDTH_PX, 43, COLOR_WHITE);
    if (!message && showing_result && operation >= ParamToCart)
      message = "Keep the original parameter range";
    if (selected && !message)
      message = "Up/Down: history   EXE: edit   EXIT: draft";
    if (message)
      os_draw_string_small(4, LCD_HEIGHT_PX - 43, COLOR_BLACK, COLOR_WHITE, message);
    const int bar_top = LCD_HEIGHT_PX - 24;
    const int bar_color = showing_result ? 0x134b : 0x11aa;
    drawRectangle(0, bar_top, LCD_WIDTH_PX, 24, bar_color);
    if (showing_result) {
      os_draw_string(4, bar_top + 4, COLOR_WHITE, bar_color, "S/D Form");
      os_draw_string(133, bar_top + 4, COLOR_WHITE, bar_color, "STO Save");
      os_draw_string(262, bar_top + 4, COLOR_WHITE, bar_color,
                     result_scrolls ? "F6 Edit" : "Up Edit");
    } else {
      static const char * const labels[] = {"Algb", "Calc", "Trig", "Math", "Eqn", "Conv"};
      for (int index = 0; index < 6; ++index)
        os_draw_string(4 + 64 * index, bar_top + 4, COLOR_WHITE, bar_color, labels[index]);
    }
    first_result_frame = false;
    int key;
    ck_getkey(&key);
    message = nullptr;
    if (key == KEY_CTRL_QUIT)
      break;
    if (selected) {
      if (key == KEY_CTRL_UP)
        selected = giacmin(selected + 1, history.size());
      else if (key == KEY_CTRL_DOWN)
        --selected;
      else if (key == KEY_CTRL_EXIT)
        selected = 0;
      else if (key == KEY_CTRL_EXE || key == KEY_CTRL_F6) {
        Draft recalled;
        if (!recalled.restore(history.input(selected))) {
          message = recalled.error();
          continue;
        }
        if (parked_draft.empty()) {
          parked_draft = draft;
          parked_operation = operation;
        }
        draft = recalled;
        operation = Calculate;
        selected = 0;
        x = -4;
        y = 0;
      }
      continue;
    }
    if (key == KEY_CTRL_EXIT || key == KEY_CTRL_QUIT) {
      if (!parked_draft.empty()) {
        draft = parked_draft;
        operation = parked_operation;
        parked_draft.clear();
        parked_operation = Calculate;
        continue;
      }
      if (operation == Calculate || showing_result)
        break;
      operation = Calculate;
      continue;
    }
    if (key == KEY_CTRL_AC) {
      draft.clear();
      operation = Calculate;
      showing_result = false;
      x = -4;
      y = 0;
      continue;
    }
    if (!showing_result && draft.empty() && !is_undef(result) &&
        (key == KEY_CTRL_SD || key == KEY_CTRL_FD || key == KEY_CHAR_STORE ||
         key == KEY_CTRL_DOWN)) {
      showing_result = true;
      first_result_frame = true;
      if (key == KEY_CTRL_DOWN)
        continue;
    }
    if (showing_result) {
      if (key == KEY_CTRL_F6 || key == KEY_CTRL_EXE || (key == KEY_CTRL_UP && !result_scrolls)) {
        showing_result = false;
        draft = last_draft;
        operation = last_operation;
        x = -4;
        y = 0;
      } else if (key == KEY_CHAR_STORE) {
        message = store_result(result);
      } else if (key == KEY_CTRL_SD || key == KEY_CTRL_FD) {
        if (giac::is_undef(approximation))
          evaluate_cas(giac::symbolic(giac::at_evalf, result), approximation);
        if (giac::is_undef(approximation) || approximation.type == giac::_STRNG ||
            (approximation.type == result.type && approximation == result)) {
          message = "No decimal form available";
        } else {
          approximate = !approximate;
          first_result_frame = true;
          x = -4;
          y = 0;
        }
      } else if (key == KEY_CTRL_LEFT || key == KEY_CTRL_RIGHT) {
        x += key == KEY_CTRL_LEFT ? -32 : 32;
      } else if (key == KEY_CTRL_UP || key == KEY_CTRL_DOWN) {
        y += key == KEY_CTRL_UP ? 24 : -24;
      }
      continue;
    }
    const int function = key_template(key);
    if (function) {
      if (!draft.insert_template(function))
        message = draft.error();
      continue;
    }
    switch (key) {
    case KEY_CTRL_EXE: {
      gen input;
      if (!draft.expression(input, operation)) {
        message = draft.error();
        continue;
      }
      const bool radians_required =
          operation >= CartToPolar && operation != CartToParam && operation != ParamToCart;
      if (radians_required && !angle_radian(contextptr)) {
        message = "Set the angle unit to radians in Classic";
        continue;
      }
      submit(operation_request(operation, input));
      continue;
    }
    case KEY_CTRL_DEL:
      draft.erase();
      continue;
    case KEY_CTRL_LEFT:
    case KEY_CTRL_RIGHT:
      draft.move(key == KEY_CTRL_RIGHT);
      continue;
    case KEY_CTRL_PAGEUP:
      selected = history.size() ? 1 : 0;
      continue;
    case KEY_CTRL_UP:
      if (draft.empty() && !last_draft.empty()) {
        draft = last_draft;
        operation = last_operation;
        continue;
      }
      draft.move_vertical(true);
      continue;
    case KEY_CTRL_DOWN:
      draft.move_vertical(false);
      continue;
    case KEY_CTRL_F1:
    case KEY_CHAR_MAT: {
      static const char * const items[] = {"Simplify", "Expand", "Factor", "Matrix and vector",
                                           nullptr};
      const int choice = key == KEY_CHAR_MAT ? 3 : select_item(items, "Algebra");
      if (choice == 3) {
        const gen request = matrix_request();
        if (!is_undef(request)) {
          operation = Calculate;
          if (!submit(request))
            message = "Check matrix entries and dimensions";
        }
      } else if (choice >= 0) {
        operation = static_cast<Operation>(Simplify + choice);
      }
      continue;
    }
    case KEY_CTRL_F2: {
      static const char * const items[] = {"Symbolic derivative",
                                           "Higher derivative",
                                           "Derivative at a point",
                                           "Limit",
                                           "Indefinite integral",
                                           "Definite integral",
                                           "Infinity",
                                           nullptr};
      const int choice = select_item(items, "Calculus templates");
      if (choice == 6) {
        if (!draft.insert(Infinity))
          message = draft.error();
      } else if (choice >= 0) {
        const int code = choice < 4 ? Derivative + choice : Integral + choice - 4;
        if (!draft.insert_template(code))
          message = draft.error();
      }
      continue;
    }
    case KEY_CTRL_F3: {
      static const char * const items[] = {
          "sin",  "cos", "tan", "Inverse sin", "Inverse cos", "Inverse tan", "Hyperbolic functions",
          nullptr};
      const int choice = select_item(items, "Trigonometry");
      if (choice == 6) {
        static const char * const hyperbolic[] = {
            "sinh", "cosh", "tanh", "Inverse sinh", "Inverse cosh", "Inverse tanh", nullptr};
        int hyperbolic_choice = select_item(hyperbolic, "Hyperbolic functions");
        if (hyperbolic_choice >= 0 && !draft.insert_template(Sinh + hyperbolic_choice))
          message = draft.error();
      } else if (choice >= 0 && !draft.insert_template(Sin + choice)) {
        message = draft.error();
      }
      continue;
    }
    case KEY_CTRL_F4: {
      static const char * const items[] = {"Fraction",
                                           "Power",
                                           "Square root",
                                           "Indefinite integral",
                                           "Definite integral",
                                           "Nth root",
                                           "Log with base",
                                           "Natural log",
                                           "Base 10 log",
                                           "e to a power",
                                           "10 to a power",
                                           "Absolute value",
                                           "Euler's constant e",
                                           "Imaginary unit i",
                                           nullptr};
      const int choice = select_item(items, "Math templates");
      if (choice == 12 || choice == 13) {
        if (!draft.insert(choice == 12 ? Euler : 'i'))
          message = draft.error();
      } else if (choice >= 0 && !draft.insert_template(Fraction + choice)) {
        message = draft.error();
      }
      continue;
    }
    case KEY_CTRL_F5: {
      static const char * const items[] = {"Insert =",    "Insert comma", "Solve for x",
                                           "Solve for y", "Solve for t",  "Solve system for x, y",
                                           "Variables",   "History",      "Ans",
                                           nullptr};
      const int choice = select_item(items, "Equations");
      if (choice == 0 || choice == 1) {
        if (!draft.insert(choice == 0 ? '=' : ','))
          message = draft.error();
      } else if (choice == 6) {
        static const char * const names[] = {"x", "y", "r", "theta", "t", nullptr};
        const int variable = select_item(names, "Insert variable");
        if (variable >= 0 && !draft.insert(variable == 3 ? Theta : names[variable][0]))
          message = draft.error();
      } else if (choice == 7) {
        selected = history.size() ? 1 : 0;
        if (!selected)
          message = "No recent calculations";
      } else if (choice == 8) {
        if (!draft.insert(Ans))
          message = draft.error();
      } else if (choice >= 0) {
        operation = static_cast<Operation>(SolveX + choice - 2);
      }
      continue;
    }
    case KEY_CTRL_F6: {
      static const char * const items[] = {"Cartesian to polar",
                                           "Cartesian to parametric",
                                           "Polar to Cartesian",
                                           "Polar to parametric",
                                           "Parametric to Cartesian",
                                           "Parametric to polar",
                                           nullptr};
      const int choice = select_item(items, "Coordinate conversion");
      if (choice >= 0) {
        operation = static_cast<Operation>(CartToPolar + choice);
        message = operation >= ParamToCart ? "Enter x(t), y(t), separated by a comma"
                                           : "Enter an equation, then press EXE";
      }
      continue;
    }
    case KEY_CHAR_FRAC:
    case KEY_CHAR_POW:
    case KEY_CHAR_SQUARE:
    case KEY_CHAR_ROOT:
    case KEY_CHAR_POWROOT:
    case KEY_CHAR_CUBEROOT: {
      const bool root = key == KEY_CHAR_ROOT || (key == KEY_CHAR_SQUARE && oldshiftstate);
      const bool nth = key == KEY_CHAR_POWROOT || key == KEY_CHAR_CUBEROOT ||
                       (key == KEY_CHAR_POW && oldshiftstate);
      const int code = key == KEY_CHAR_FRAC ? Fraction : root ? Root : nth ? NthRoot : Power;
      const int preset = key == KEY_CHAR_CUBEROOT ? '3' : key == KEY_CHAR_SQUARE && !root ? '2' : 0;
      if (!draft.insert_template(code, preset))
        message = draft.error();
      continue;
    }
    case KEY_CHAR_EXP:
      key = ScientificExponent;
      break;
    case KEY_CHAR_ANS:
      key = Ans;
      break;
    case KEY_CHAR_PI:
      key = Pi;
      break;
    case KEY_CHAR_IMGNRY:
      key = 'i';
      break;
    case KEY_CTRL_XTT:
      key = xthetat ? 't' : 'x';
      break;
    case KEY_CHAR_PLUS:
      key = '+';
      break;
    case KEY_CHAR_MINUS:
    case KEY_CHAR_PMINUS:
      key = '-';
      break;
    case KEY_CHAR_MULT:
      key = '*';
      break;
    case KEY_CHAR_DIV:
      key = '/';
      break;
    case KEY_CHAR_EQUAL:
      key = '=';
      break;
    case KEY_CHAR_COMMA:
      key = ',';
      break;
    case KEY_CHAR_LPAR:
      key = '(';
      break;
    case KEY_CHAR_RPAR:
      key = ')';
      break;
    }
    if (digit(key) || letter(key) || precedence(key) || separator(key) || key == '.' ||
        key == '(' || key == ')' || key == ScientificExponent || (key >= Ans && key <= Theta)) {
      if (!draft.insert(key))
        message = draft.error();
    }
  }
  dconsole_mode = console_mode;
}
