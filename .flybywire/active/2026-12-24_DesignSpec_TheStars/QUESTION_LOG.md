# Question Log — TheStars

## Original Design Ask

> This is a brand new project, we'll be using FlyByWire for this first workflow - "C:\Users\Matt\source\repos\FlyByWire\versions\v3"  <---start with the router.  I have another project called Cinematic Shaders that was written for Kerbal Space Program, here "C:\Users\Matt\source\repos\CinematicShaders" - what I would like to do is turn the procedural starfield portion into a general C++ and HLSL library that others can use.  This is potentially a large project with many steps, and it will likely make sense during the work to delegate the work to sub-agents on the secondary profile at times.  There are a few things to consider in terms of providing all of it as a general library - first, the scripts that convert the sky from the hipparcos CSV files into the .bin files used by Cinematic Shaders.  Second, anyting that is KSP-specific needs to be re-evaluated, however *most* of that is related to byproducts of replacing the sky(cubemaps etc) not necessarily to the sky itself.  Third, the "generator" - because KSP provides a visualizer(the game itself), a UI, etc, we were able to build that into the game.  I think we should include a generator as a standalone "viewport" (look around with mouse while holding right click, UI with settings - we can use DearImGui for that and just duplicate the KSP settings UI) - it would be a simple DirectX rendering viewport with just our fullscreen star rendering so people could preview the sky and use the save/load etc.  It also gives us a way to test and validate our work, set up indepth performance profiling, offer cubemap-face exports etc.   The primary "sell" of this will be that it's the real sky, real stars, with customizable parameters to show it off how you want, with the generator "preview" being for people who want to save the stars out as a cubemap, create their own procedural sky, or just determine what rendering parameters make sense for the real stars in their game.  Currently this project is not a git repo, so the first steps should involve initializing the repo and setting up the remote and establishing a commit procedure.  We should use https://www.conventionalcommits.org/en/v1.0.0/ to guide our commit messages and should make note of that in the agents.md file(which should be created here as well).

## Phase 0

No user questions were asked. Local research was performed first as required.

## Phase 1

Pending user approval to begin intent and scope clarification.
