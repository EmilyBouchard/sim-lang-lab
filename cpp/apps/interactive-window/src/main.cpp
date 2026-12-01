#include <CLI11.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_video.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <memory>
#include <numbers>
#include <optional>
#include <print>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace
{
constexpr const char WindowTitle[] = "interactive-window";
constexpr int WindowWidth = 800;
constexpr int WindowHeight = 600;
constexpr SDL_WindowFlags WindowFlags = 0;
constexpr double FpsWindow = 0.5;
constexpr double RectangleSpeed = 200;
constexpr double RSQRT2 = 0.7071067811865475;

// Calls SDL_Quit when it goes out of scope. Created right after a successful SDL_Init, and declared
// before the window and renderer, so they are destroyed first (renderer, window, then SDL_Quit).
struct SdlQuitGuard
{
    ~SdlQuitGuard() { SDL_Quit(); }
};

struct WindowDeleter
{
    void operator()(SDL_Window* w) const { SDL_DestroyWindow(w); }
};
struct RendererDeleter
{
    void operator()(SDL_Renderer* r) const { SDL_DestroyRenderer(r); }
};

struct Options
{
    std::optional<std::uint64_t> max_frames;

    static std::variant<Options, int> FromParsing(int argc, char** argv)
    {
        Options options;

        CLI::App app{
            "Open an interactive SDL3 window drawing a circle, a rectable, and a triangle."};

        app.add_option("--frames", options.max_frames, "Exit after N frames")->type_name("N");

        app.failure_message(CLI::FailureMessage::help);

        try
        {
            app.parse(argc, argv);
        }
        catch (const CLI::ParseError& e)
        {
            return app.exit(e);
        }

        return options;
    }
};

struct Point
{
    double x;
    double y;

    SDL_FPoint toFPoint() const
    {
        return SDL_FPoint{
            (float)x,
            (float)y,
        };
    }

    SDL_Vertex toVertex(SDL_FColor color) const
    {
        return SDL_Vertex{
            toFPoint(),
            color,
            SDL_FPoint{},
        };
    }
};

std::vector<Point> TrianglePoints(Point origin, double radius)
{
    std::vector<Point> points(4);
    for (int i = 0; i < 4; ++i)
    {
        double angle = 3 * std::numbers::pi / 2 + i * (2 * std::numbers::pi / 3);
        points[i] = Point{
            origin.x + radius * std::cos(angle),
            origin.y + radius * std::sin(angle),
        };
    }

    return points;
}

std::vector<Point> CircleTriangles(Point origin, double radius)
{
    constexpr int steps = 32;
    constexpr double stepAngle = std::numbers::pi * 2 / steps;
    std::vector<Point> points(steps * 3);

    auto pointN = [origin, radius](int n)
    {
        return Point{
            origin.x + radius * std::cos(n * stepAngle),
            origin.y + radius * std::sin(n * stepAngle),
        };
    };

    for (int i = 0; i < steps; ++i)
    {
        int k = i * 3;
        points[k] = pointN(i);
        points[k + 1] = pointN(i + 1);
        points[k + 2] = origin;
    }

    return points;
}

#define SDL_CHECK(expression) ::sdl_check((expression), #expression)

void sdl_check(bool result, std::string_view expression)
{
    if (result)
        return;
    auto method = expression.substr(0, expression.find_first_of(" ("));
    std::string message = std::format("{} failed: {}", method, SDL_GetError());
    std::println(stderr, "{}", message);
    throw new std::runtime_error(std::move(message));
}

void drain_events(std::vector<SDL_Event>& events)
{
    events.clear();
    SDL_Event e;
    while (SDL_PollEvent(&e))
        events.push_back(e);
}

void render(SDL_Renderer* renderer)
{
    SDL_FRect rect{
        100,
        100,
        100,
        100,
    };

    constexpr SDL_FColor circleColor{
        0,
        0,
        1,
        1,
    };

    auto circleTriangles =
        CircleTriangles(Point{400, 300}, 50) |
        std::views::transform([circleColor](const Point& p) { return p.toVertex(circleColor); }) |
        std::ranges::to<std::vector>();

    auto trianglePoints = TrianglePoints(Point{400, 300}, 30) |
                          std::views::transform([](const Point& p) { return p.toFPoint(); }) |
                          std::ranges::to<std::vector>();

    SDL_CHECK(SDL_SetRenderDrawColor(renderer, 45, 45, 45, 255));
    SDL_CHECK(SDL_RenderClear(renderer));
    SDL_CHECK(SDL_RenderGeometry(renderer, nullptr, circleTriangles.data(), circleTriangles.size(),
                                 nullptr, 0));
    SDL_CHECK(SDL_SetRenderDrawColor(renderer, 0, 255, 0, 255));
    SDL_CHECK(SDL_RenderFillRect(renderer, &rect));
    SDL_CHECK(SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255));
    SDL_CHECK(SDL_RenderLines(renderer, trianglePoints.data(), trianglePoints.size()));
    SDL_CHECK(SDL_RenderPresent(renderer));
}

int loop(SDL_Renderer* renderer, const Options& options)
{
    bool running = true;
    std::vector<SDL_Event> events;
    for (std::uint64_t frame = 0; running && (!options.max_frames || frame != *options.max_frames);
         ++frame)
    {
        drain_events(events);
        for (auto&& event : events)
        {
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE))
            {
                running = false;
            }
        }

        render(renderer);
    }
    return 0;
}

int run(const Options& options)
try
{
    SDL_CHECK(SDL_Init(SDL_INIT_VIDEO));
    SdlQuitGuard sdl;

    SDL_Window* raw_window = nullptr;
    SDL_Renderer* raw_renderer = nullptr;
    SDL_CHECK(SDL_CreateWindowAndRenderer(WindowTitle, WindowWidth, WindowHeight, WindowFlags,
                                          &raw_window, &raw_renderer));
    std::unique_ptr<SDL_Window, WindowDeleter> window{raw_window};
    std::unique_ptr<SDL_Renderer, RendererDeleter> renderer{raw_renderer};

    // Scope exit destroys the renderer, then the window, then calls SDL_Quit.
    return loop(raw_renderer, options);
}
catch (const std::exception&)
{
    return 1;
}

// For use with std::visit
template <class... Ts> struct overloaded : Ts...
{
    using Ts::operator()...;
};
}  // namespace

int main(int argc, char** argv)
{
    auto parseResult = Options::FromParsing(argc, argv);
    return std::visit(
        overloaded{
            [](const Options& o) { return run(o); },
            [](int code) { return code; },
        },
        parseResult);
}
