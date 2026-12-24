# Infrastructure

Infrastructure contains checked file formats, JSON stores, WIC, D3D11, Win32, Dear ImGui, timing, and diagnostics implementations. Targets must expose only their required dependencies. `TheStars::D3D11` depends on Core directly and remains independent of the generator.
