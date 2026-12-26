#include "htpd/search_network.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <map>
#include <new>
#include <unordered_map>

#include "htpd/bundle_reader.hpp"
#include "htpd/json.hpp"
#include "net_kernels.hpp"
#include "parallel.hpp"

namespace htpd {

namespace net {

namespace {

constexpr std::size_t kInputsAtOnce = 256;   // of a product: with 32 outputs they fill two thirds of the nearest cache
constexpr std::size_t kAlign = 64;   // bytes: the size of a cache line and of the widest register

// Numbers that start at a cache line, all 0 at first.
template <class T>
class Room {
public:
    Room() = default;
    explicit Room(std::size_t n) : data_(static_cast<T*>(::operator new[](std::max<std::size_t>(n, 1) * sizeof(T), std::align_val_t{kAlign}))) {
        std::fill_n(data_.get(), n, T{});
    }
    T* get() const { return data_.get(); }
    T* row(std::size_t r, std::size_t step) const { return data_.get() + r * step; }

private:
    struct Free {
        void operator()(T* p) const { ::operator delete[](p, std::align_val_t{kAlign}); }
    };
    std::unique_ptr<T[], Free> data_;
};
using Floats = Room<float>;

std::size_t up_to(std::size_t n, std::size_t step) { return (n + step - 1) / step * step; }

}  // namespace

// A table of the file. The bytes may stand anywhere, so numbers are copied before they are used.
struct Table {
    std::string type;
    std::vector<std::size_t> shape;
    std::string_view bytes;

    std::vector<float> floats() const {
        std::vector<float> out(bytes.size() / sizeof(float));
        if (!out.empty()) std::memcpy(out.data(), bytes.data(), out.size() * sizeof(float));   // a table that is missing has no bytes at all
        return out;
    }
    const std::int8_t* small() const { return reinterpret_cast<const std::int8_t*>(bytes.data()); }
};

class Tables {
public:
    std::map<std::string, Table, std::less<>> all;
    std::string wrong;   // the first table that is missing or has another shape

    // The table with this name, type and shape; an empty one, and `wrong` is set, when there is none.
    Table get(const std::string& name, std::string_view type, std::vector<std::size_t> shape) {
        const auto it = all.find(name);
        if (it != all.end() && it->second.type == type && it->second.shape == shape) return it->second;
        if (wrong.empty()) wrong = it == all.end() ? std::format("the table '{}' is missing", name) : std::format("the table '{}' has a wrong size", name);
        return {};
    }
};

// Some rows that go into products: as they are, and as whole numbers where the processor is faster with them.
struct Rows {
    const float* x = nullptr;
    std::size_t step = 0, rows = 0;
    const std::int16_t* whole = nullptr;
    const float* whole_steps = nullptr;
};

// y = W x + b. A weight is one byte; every output has the step that it is multiplied with.
class Product {
public:
    Product() = default;
    Product(Tables& tables, const std::string& name, std::size_t outputs, std::size_t inputs)
        : inputs_(inputs), outputs_(outputs), table_(tables.get(name, "i8", {outputs, inputs})),
          step_table_(tables.get(name + ".step", "f32", {outputs})), bias_table_(tables.get(name + ".b", "f32", {outputs})) {}

    // Puts the weights of the outputs that are computed side by side next to each other: one input after the other, or
    // for whole numbers two inputs after two.
    void pack(const Kernels& k) {
        panel_ = k.panel;
        const std::size_t together = k.whole_product != nullptr ? 2 : 1;
        packed_inputs_ = up_to(inputs_, together);
        const std::size_t outputs = up_to(outputs_, panel_);
        packed_.assign(outputs * packed_inputs_, 0);
        const std::vector<float> steps = step_table_.floats(), bias = bias_table_.floats();
        steps_ = Floats(outputs);
        bias_ = Floats(outputs);
        std::ranges::copy(steps, steps_.get());
        std::ranges::copy(bias, bias_.get());
        for (std::size_t from = 0; from < outputs_; from += panel_) {
            std::int8_t* const to = packed_.data() + from * packed_inputs_;
            for (std::size_t o = from; o < std::min(outputs_, from + panel_); ++o) {
                const std::int8_t* const row = table_.small() + o * inputs_;
                for (std::size_t t = 0; t < together; ++t) {
                    std::int8_t* at = to + (o - from) * together + t;
                    for (std::size_t i = t; i < inputs_; i += together, at += panel_ * together) *at = row[i];
                }
            }
        }
    }

    // The largest whole number for an input: so large that no sum can be too large for 32 bits.
    static float most_whole(std::size_t inputs) { return std::min(32767.0f, std::floor(2147483647.0f / (128.0f * static_cast<float>(inputs + 1)))); }

    // `panel` and `whole_panel`: room for the weights of one panel. They stay in the near cache while all rows use them.
    void run(const Kernels& k, const Rows& in, float* y, std::size_t y_step, float* panel, std::int16_t* whole_panel) const {
        for (std::size_t from = 0; from < outputs_; from += panel_) {
            const std::int8_t* const weights = packed_.data() + from * packed_inputs_;
            const float *const steps = steps_.get() + from, *const bias = bias_.get() + from;
            if (in.whole != nullptr) {
                k.widen(weights, packed_inputs_ * panel_, whole_panel);
                k.whole_product(in.whole, in.step, in.whole_steps, in.rows, packed_inputs_, whole_panel, steps, bias, y + from, y_step);
                continue;
            }
            for (std::size_t i = 0; i < inputs_; i += kInputsAtOnce) {
                const std::size_t inputs = std::min(kInputsAtOnce, inputs_ - i);
                k.unpack(weights + i * panel_, steps, inputs, panel);
                k.product(in.x + i, in.step, in.rows, inputs, panel, panel_, i == 0 ? bias : y + from, i == 0 ? 0 : y_step, y + from, y_step);
            }
        }
    }

private:
    std::size_t inputs_ = 0, outputs_ = 0, panel_ = 0, packed_inputs_ = 0;
    Table table_, step_table_, bias_table_;
    std::vector<std::int8_t> packed_;
    Floats steps_, bias_;
};

struct Shape {
    std::string name;
    std::size_t layers = 0, width = 0, heads = 0, inner = 0, keep = 0, places = 0, words = 0, most = 0;
};

// One judge: a BERT network. A text is a list of rows, one for each piece; a layer mixes the rows (every piece looks at
// every other one) and then works on each row alone. The first row, [CLS], holds the answer at the end.
class Judge {
public:
    Judge(Tables& t, Shape shape) : shape_(std::move(shape)) {
        const std::size_t w = shape_.width;
        const std::string& n = shape_.name;
        words_ = t.get(n + ".words", "i8", {shape_.words, w}).small();
        word_steps_ = t.get(n + ".words.step", "f32", {shape_.words}).floats();
        places_ = t.get(n + ".places", "f32", {shape_.places, w}).floats();
        parts_ = t.get(n + ".parts", "f32", {2, w}).floats();
        none_.assign(w, 0.0f);
        scale_ = t.get(n + ".norm.w", "f32", {w}).floats();
        shift_ = t.get(n + ".norm.b", "f32", {w}).floats();
        for (std::size_t i = 0; i < shape_.layers && t.wrong.empty(); ++i) {
            const std::string l = std::format("{}.{}.", n, i);
            Layer& layer = layers_.emplace_back();
            layer.q = Product(t, l + "q", w, w);
            layer.k = Product(t, l + "k", w, w);
            layer.v = Product(t, l + "v", w, w);
            layer.o = Product(t, l + "o", w, w);
            layer.f1 = Product(t, l + "f1", shape_.inner, w);
            layer.f2 = Product(t, l + "f2", w, shape_.inner);
            layer.scale1 = t.get(l + "n1.w", "f32", {w}).floats();
            layer.shift1 = t.get(l + "n1.b", "f32", {w}).floats();
            layer.scale2 = t.get(l + "n2.w", "f32", {w}).floats();
            layer.shift2 = t.get(l + "n2.b", "f32", {w}).floats();
        }
        pool_ = t.get(n + ".pool", "f32", {w, w}).floats();
        pool_shift_ = t.get(n + ".pool.b", "f32", {w}).floats();
        const auto out = t.all.find(n + ".out");
        outputs_ = out != t.all.end() && out->second.shape == std::vector<std::size_t>{2, w} ? 2 : 1;
        out_ = t.get(n + ".out", "f32", {outputs_, w}).floats();
        out_shift_ = t.get(n + ".out.b", "f32", {outputs_}).floats();
    }

    const Shape& shape() const { return shape_; }

    void pack(const Kernels& k, unsigned threads) {
        std::vector<Product*> products;
        for (Layer& l : layers_) products.insert(products.end(), {&l.q, &l.k, &l.v, &l.o, &l.f1, &l.f2});
        parallel(products.size(), threads, [&](std::size_t i) { products[i]->pack(k); });
        step_ = up_to(shape_.width, k.panel);
        inner_step_ = up_to(shape_.inner, k.panel);
        head_width_ = shape_.width / shape_.heads;
    }

    // What the first layer makes of the question: the same for every passage, so it is computed once.
    struct Question {
        std::size_t rows = 0;
        Floats x, q, k, v;
    };

    // The room for the sums of one text.
    struct Work {
        Floats x, q, k, v, mixed, y, inner, looks, turned, head, panel, zero, whole_steps;
        Room<std::int16_t> whole, whole_panel;
    };

    Work room(const Kernels& k) const {
        const std::size_t t = up_to(shape_.most, k.panel), extra = k.panel;   // a row may be read and written past its end
        const auto rows = [&](std::size_t step) { return Floats(shape_.most * step + extra); };
        const std::size_t widest = std::max(step_, inner_step_);
        return {rows(step_), rows(step_), rows(step_), rows(step_), rows(step_), rows(step_), rows(inner_step_), rows(t),
                Floats(t * head_width_), rows(up_to(head_width_, k.panel)), Floats(widest * k.panel), Floats(k.panel), Floats(shape_.most),
                Room<std::int16_t>(shape_.most * widest), Room<std::int16_t>(widest * k.panel)};
    }

    Question begin(const Kernels& k, std::span<const int> pieces, Work& w) const {
        Question out;
        out.rows = pieces.size();
        for (Floats* f : {&out.x, &out.q, &out.k, &out.v}) *f = Floats(out.rows * step_ + k.panel);
        for (std::size_t r = 0; r < pieces.size(); ++r) embed(k, pieces[r], r, 0, out.x.row(r, step_));
        const Layer& l = layers_.front();
        const Rows in = rows_of(k, out.x.get(), step_, out.rows, shape_.width, w);
        run(k, l.q, in, out.q.get(), step_, w);
        run(k, l.k, in, out.k.get(), step_, w);
        run(k, l.v, in, out.v.get(), step_, w);
        return out;
    }

    // `rest`: the pieces after the question, with the last [SEP].
    float score(const Kernels& k, const Question& question, std::span<const int> rest, Work& w) const {
        const std::size_t first = question.rows, rows = first + rest.size(), width = shape_.width;
        std::copy_n(question.x.get(), first * step_, w.x.get());
        for (std::size_t r = 0; r < rest.size(); ++r) embed(k, rest[r], first + r, 1, w.x.row(first + r, step_));

        for (std::size_t n = 0; n < layers_.size(); ++n) {
            const Layer& l = layers_[n];
            const std::size_t made = n + 1 == layers_.size() ? 1 : rows;   // of the last layer only the first row is needed
            const std::size_t known = n == 0 ? first : 0;
            if (known > 0) {
                std::copy_n(question.q.get(), known * step_, w.q.get());
                std::copy_n(question.k.get(), known * step_, w.k.get());
                std::copy_n(question.v.get(), known * step_, w.v.get());
            }
            Rows in = rows_of(k, w.x.row(known, step_), step_, rows - known, width, w);
            run(k, l.k, in, w.k.row(known, step_), step_, w);
            run(k, l.v, in, w.v.row(known, step_), step_, w);
            in.rows = made > known ? made - known : 0;
            run(k, l.q, in, w.q.row(known, step_), step_, w);
            for (std::size_t h = 0; h < shape_.heads; ++h) look(k, h * head_width_, made, rows, w);
            run(k, l.o, rows_of(k, w.mixed.get(), step_, made, width, w), w.y.get(), step_, w);
            for (std::size_t r = 0; r < made; ++r) k.add_and_norm(w.x.row(r, step_), w.y.row(r, step_), width, l.scale1.data(), l.shift1.data());
            run(k, l.f1, rows_of(k, w.x.get(), step_, made, width, w), w.inner.get(), inner_step_, w);
            for (std::size_t r = 0; r < made; ++r) k.gelu(w.inner.row(r, inner_step_), shape_.inner);
            run(k, l.f2, rows_of(k, w.inner.get(), inner_step_, made, shape_.inner, w), w.y.get(), step_, w);
            for (std::size_t r = 0; r < made; ++r) k.add_and_norm(w.x.row(r, step_), w.y.row(r, step_), width, l.scale2.data(), l.shift2.data());
        }

        float* const answer = w.y.get();
        for (std::size_t i = 0; i < width; ++i) answer[i] = std::tanh(k.dot(pool_.data() + i * width, w.x.get(), width) + pool_shift_[i]);
        float s = k.dot(out_.data(), answer, width) + out_shift_[0];
        if (outputs_ == 2) s = k.dot(out_.data() + width, answer, width) + out_shift_[1] - s;
        return std::isfinite(s) ? s : -std::numeric_limits<float>::max();   // a damaged table: the score of the worst passage
    }

private:
    struct Layer {
        Product q, k, v, o, f1, f2;
        std::vector<float> scale1, shift1, scale2, shift2;
    };

    // The rows for one or more products. The whole numbers stay in `w` until the next call.
    static Rows rows_of(const Kernels& k, const float* x, std::size_t step, std::size_t rows, std::size_t inputs, Work& w) {
        if (k.whole_product == nullptr) return {x, step, rows};
        const float most = Product::most_whole(inputs);
        for (std::size_t r = 0; r < rows; ++r) w.whole_steps.get()[r] = k.to_whole(x + r * step, step, most, w.whole.row(r, step));
        return {x, step, rows, w.whole.get(), w.whole_steps.get()};
    }

    static void run(const Kernels& k, const Product& p, const Rows& in, float* y, std::size_t y_step, Work& w) {
        if (in.rows > 0) p.run(k, in, y, y_step, w.panel.get(), w.whole_panel.get());
    }

    void embed(const Kernels& k, int piece, std::size_t place, std::size_t part, float* x) const {
        const std::size_t w = shape_.width;
        for (std::size_t i = 0; i < w; ++i) x[i] = places_[place * w + i] + parts_[part * w + i];
        k.add_scaled(x, words_ + static_cast<std::size_t>(piece) * w, word_steps_[static_cast<std::size_t>(piece)], w);
        k.add_and_norm(x, none_.data(), w, scale_.data(), shift_.data());
    }

    // One head: each of the first `made` rows looks at all `rows` rows and takes a share of each. `at`: where its numbers stand.
    void look(const Kernels& k, std::size_t at, std::size_t made, std::size_t rows, Work& w) const {
        const std::size_t p = k.panel, width = head_width_, looks_step = up_to(rows, p), head_step = up_to(width, p);
        for (std::size_t from = 0; from < rows; from += p) {   // the keys of p rows side by side
            float* const turned = w.turned.get();
            const std::size_t n = std::min(p, rows - from);
            for (std::size_t i = 0; i < width; ++i) {
                for (std::size_t r = 0; r < n; ++r) turned[i * p + r] = w.k.row(from + r, step_)[at + i];
                for (std::size_t r = n; r < p; ++r) turned[i * p + r] = 0;
            }
            k.product(w.q.get() + at, step_, made, width, turned, p, w.zero.get(), 0, w.looks.get() + from, looks_step);
        }
        const float factor = 1.0f / std::sqrt(static_cast<float>(width));
        for (std::size_t r = 0; r < made; ++r) k.shares(w.looks.row(r, looks_step), rows, factor);
        for (std::size_t from = 0; from < width; from += p) {
            k.product(w.looks.get(), looks_step, made, rows, w.v.get() + at + from, step_, w.zero.get(), 0, w.head.get() + from, head_step);
        }
        for (std::size_t r = 0; r < made; ++r) std::copy_n(w.head.row(r, head_step), width, w.mixed.row(r, step_) + at);
    }

    Shape shape_;
    const std::int8_t* words_ = nullptr;
    std::vector<float> word_steps_, places_, parts_, scale_, shift_, pool_, pool_shift_, out_, out_shift_, none_;
    std::vector<Layer> layers_;
    std::size_t outputs_ = 1, step_ = 0, inner_step_ = 0, head_width_ = 0;
};

}  // namespace net

namespace {

constexpr std::string_view kStart = "HTPDNN1\n";

std::optional<std::size_t> size_in(const json::Value& v, std::string_view name, std::size_t least, std::size_t most) {
    const json::Value* const found = v.find(name);
    const auto n = found != nullptr ? found->integer() : std::nullopt;
    if (!n || *n < static_cast<std::int64_t>(least) || *n > static_cast<std::int64_t>(most)) return std::nullopt;
    return static_cast<std::size_t>(*n);
}

std::optional<float> number_in(const json::Value& v, std::string_view name) {
    const json::Value* const found = v.find(name);
    const auto n = found != nullptr ? found->number() : std::nullopt;
    if (!n || std::abs(*n) > 1e30) return std::nullopt;
    return static_cast<float>(*n);
}

// The tables that the head names; an error when one of them is not inside the file.
Result<net::Tables> read_tables(const json::Value& head, std::string_view data) {
    net::Tables tables;
    const json::Value* const list = head.find("tensors");
    if (list == nullptr) return fail("the head names no tables");
    for (const json::Value& t : list->items) {
        const json::Value *name = t.find("name"), *type = t.find("type"), *shape = t.find("shape");
        const auto at = size_in(t, "at", 0, data.size());
        if (name == nullptr || type == nullptr || shape == nullptr || !at) return fail("a table of the head is not described well");
        const std::size_t bytes_each = type->text == "f32" ? 4 : type->text == "i8" || type->text == "u8" ? 1 : 0;
        net::Table table;
        table.type = type->text;
        std::size_t room = bytes_each > 0 ? (data.size() - *at) / bytes_each : 0, count = 1;
        for (const json::Value& side : shape->items) {
            const auto n = side.integer();
            if (!n || *n < 1 || static_cast<std::uint64_t>(*n) > room / count) return fail(std::format("the table '{}' is not inside the file", name->text));
            count *= static_cast<std::size_t>(*n);   // never more than `room`
            table.shape.push_back(static_cast<std::size_t>(*n));
        }
        if (count > room) return fail(std::format("the table '{}' is not inside the file", name->text));
        table.bytes = data.substr(*at, count * bytes_each);
        tables.all.insert_or_assign(name->text, std::move(table));
    }
    return tables;
}

Result<std::string_view> list_in(const net::Tables& tables, const std::string& name) {
    const auto it = tables.all.find(name);
    if (it == tables.all.end() || it->second.type != "u8") return fail(std::format("the table '{}' is missing", name));
    return it->second.bytes;
}

}  // namespace

SearchNetwork::SearchNetwork() = default;
SearchNetwork::SearchNetwork(SearchNetwork&&) noexcept = default;
SearchNetwork& SearchNetwork::operator=(SearchNetwork&&) noexcept = default;
SearchNetwork::~SearchNetwork() = default;

Result<SearchNetwork> SearchNetwork::read(std::string_view file) {
    if constexpr (std::endian::native != std::endian::little) return fail("the search network does not run on this kind of processor");
    if (!file.starts_with(kStart) || file.size() < 12) return fail("this is no search network of htpd");
    std::uint32_t head_size = 0;
    std::memcpy(&head_size, file.data() + kStart.size(), 4);
    const std::size_t body = net::up_to(std::size_t{12} + head_size, 64);
    if (body > file.size()) return fail("the search network is damaged: its end is missing");
    const auto head = json::parse(file.substr(12, head_size));
    if (!head) return fail("the search network is damaged: its head is " + head.error().message);
    if (size_in(*head, "format", 1, 1) != 1u) return fail("the search network has a form that this version of htpd does not know");

    auto tables = read_tables(*head, file.substr(body));
    if (!tables) return fail("the search network is damaged: " + tables.error().message);
    SearchNetwork n;
    if (const json::Value* info = head->find("info")) n.info_ = info->text;
    n.unsure_below_ = number_in(*head, "unsure_below");
    n.gap_ = number_in(*head, "gap");
    n.candidates_ = size_in(*head, "read", 0, 1'000'000).value_or(0);

    const auto list = list_in(*tables, "judge.vocab");
    if (!list) return fail("the search network is damaged: " + list.error().message);
    auto pieces = WordPieces::read(*list);
    if (!pieces) return fail("the search network is damaged: " + pieces.error().message);
    n.pieces_ = std::move(*pieces);

    const auto places = size_in(*head, "places", 8, 1 << 20), question = size_in(*head, "q_max", 1, 1024), all = size_in(*head, "n_max", 8, 1024);
    if (!places || !question || !all || *all > *places || *question + 4 > *all) return fail("the search network is damaged: wrong sizes for its texts");
    n.question_most_ = *question;
    n.all_most_ = *all;

    const json::Value* const judges = head->find("judges");
    if (judges == nullptr || judges->items.empty() || judges->items.size() > 4) return fail("the search network must have one to four judges");
    for (const json::Value& j : judges->items) {
        const json::Value* const name = j.find("name");
        const auto layers = size_in(j, "layers", 1, 48), width = size_in(j, "width", 1, 4096), heads = size_in(j, "heads", 1, 256),
                   inner = size_in(j, "inner", 1, 16384), keep = size_in(j, "keep", 0, 1'000'000);
        if (name == nullptr || !layers || !width || !heads || !inner || !keep || *width % *heads != 0) return fail("the search network is damaged: a judge has wrong sizes");
        n.judges_.push_back(std::make_unique<net::Judge>(*tables, net::Shape{name->text, *layers, *width, *heads, *inner, *keep, *places, n.pieces_.size(), *all}));
    }

    const json::Value* const finder = head->find("finder");
    const auto finder_width = finder != nullptr ? size_in(*finder, "width", 1, 4096) : std::nullopt;
    const auto finder_list = list_in(*tables, "finder.vocab");
    if (!finder_width || !finder_list) return fail("the search network is damaged: it has no finder");
    n.finder_width_ = *finder_width;
    n.finder_row_.assign(n.pieces_.size(), -1);
    std::size_t rows = 0;
    for (std::size_t from = 0; from <= finder_list->size(); ++rows) {
        const std::size_t end = std::min(finder_list->find('\n', from), finder_list->size());
        const int piece = n.pieces_.find(finder_list->substr(from, end - from));
        if (piece >= 0 && piece != n.pieces_.unknown()) n.finder_row_[static_cast<std::size_t>(piece)] = static_cast<std::int32_t>(rows);
        from = end + 1;
    }
    n.finder_words_ = tables->get("finder.words", "i8", {rows, n.finder_width_}).small();
    n.finder_step_ = tables->get("finder.words.step", "f32", {rows}).floats();
    if (!tables->wrong.empty()) return fail("the search network is damaged: " + tables->wrong);

    n.use_kernels(net::kernels().front()->name);
    return n;
}

Result<SearchNetwork> SearchNetwork::open(const std::filesystem::path& file) {
    const auto bytes = read_file_bytes(file);
    if (!bytes) return std::unexpected(bytes.error());
    std::vector<char> owned(bytes->begin(), bytes->end());   // a vector keeps its bytes in place when it is moved
    auto n = read({owned.data(), owned.size()});
    if (!n) return fail(std::format("'{}': {}", file.string(), n.error().message));
    n->owned_ = std::move(owned);
    return n;
}

bool SearchNetwork::use_kernels(std::string_view name) {
    for (const net::Kernels* k : net::kernels()) {
        if (k->name != name) continue;
        kernels_ = k;
        for (const auto& judge : judges_) judge->pack(*k, processors());
        return true;
    }
    return false;
}

std::string_view SearchNetwork::kernels() const { return kernels_->name; }

std::size_t SearchNetwork::keep(std::size_t judge) const { return judges_[judge]->shape().keep; }

std::vector<float> SearchNetwork::meaning(std::span<const int> pieces) const {
    std::vector<float> out(finder_width_, 0.0f);
    for (const int piece : pieces) {
        const std::int32_t row = finder_row_[static_cast<std::size_t>(piece)];
        if (row < 0) continue;
        const auto r = static_cast<std::size_t>(row);
        kernels_->add_scaled(out.data(), finder_words_ + r * finder_width_, finder_step_[r], finder_width_);
    }
    const float length = std::sqrt(kernels_->dot(out.data(), out.data(), finder_width_));
    const float one = std::isfinite(length) && length > 1e-9f ? 1.0f / length : 0.0f;
    for (float& x : out) x = std::isfinite(x) ? x * one : 0.0f;
    return out;
}

float SearchNetwork::likeness(std::span<const float> a, std::span<const float> b) const { return kernels_->dot(a.data(), b.data(), finder_width_); }

std::vector<float> SearchNetwork::scores(std::size_t judge, std::span<const int> question, std::span<const std::span<const int>> passages,
                                         unsigned threads) const {
    const net::Judge& j = *judges_[judge];
    // [CLS] question [SEP] passage [SEP]
    std::vector<int> start{pieces_.start()};
    const auto asked = question.first(std::min(question.size(), question_most_));
    start.insert(start.end(), asked.begin(), asked.end());
    start.push_back(pieces_.end());
    const std::size_t most = all_most_ - start.size() - 1;

    // Passages that begin with the same pieces have the same score: each text is read once. The longest first, so that
    // no processor is still busy with a long one when the others have finished.
    std::vector<std::span<const int>> texts;
    for (const auto& p : passages) texts.push_back(p.first(std::min(p.size(), most)));
    std::vector<std::size_t> order(texts.size()), first(texts.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::ranges::sort(order, [&](std::size_t a, std::size_t b) {
        if (texts[a].size() != texts[b].size()) return texts[a].size() > texts[b].size();
        const int c = texts[a].empty() ? 0 : std::memcmp(texts[a].data(), texts[b].data(), texts[a].size_bytes());
        return c != 0 ? c < 0 : a < b;
    });
    std::vector<std::size_t> read;
    for (const std::size_t i : order) {
        const bool again = !read.empty() && std::ranges::equal(texts[read.back()], texts[i]);
        if (!again) read.push_back(i);
        first[i] = read.back();
    }

    std::vector<float> out(texts.size(), 0.0f);
    if (read.empty()) return out;
    net::Judge::Work room = j.room(*kernels_);
    const net::Judge::Question begun = j.begin(*kernels_, start, room);
    parallel_with(read.size(), processors(threads), [&] { return j.room(*kernels_); }, [&](std::size_t i, net::Judge::Work& work) {
        std::vector<int> rest(texts[read[i]].begin(), texts[read[i]].end());
        rest.push_back(pieces_.end());
        out[read[i]] = j.score(*kernels_, begun, rest, work);
    });
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = out[first[i]];
    return out;
}

}  // namespace htpd
