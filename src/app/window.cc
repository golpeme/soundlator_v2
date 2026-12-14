#include "app/window.h"

#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <implot.h>

#include <cstdio>

namespace app {
	static void GlfwErrorCallback(int code, const char* description) {
		std::fprintf(stderr, "GLFW error %d: %s\n", code, description);
	}

	Window::~Window() { shutdown(); }

	bool Window::init(int width, int height, const char* title) {
		glfwSetErrorCallback(GlfwErrorCallback);
		if (!glfwInit()) return false;

		//openGL 3.0 + GLSL 130 
		//as simple as it can be for the program to work
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);

		//monitor and share as nullptrs -> takes default
		window_ = glfwCreateWindow(width, height, title, nullptr, nullptr);
		if (!window_) {
			glfwTerminate();
			return false;
		}

		glfwMakeContextCurrent(window_);
		glfwSwapInterval(1); //vsync

		IMGUI_CHECKVERSION();
		ImGui::CreateContext();
		ImPlot::CreateContext();

		ImGuiIO& io = ImGui::GetIO();
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
		#ifdef IMGUI_HAS_DOCK
		//for multiple windows to dock
		io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		#endif

		ImGui::StyleColorsDark();

		ImGui_ImplGlfw_InitForOpenGL(window_, true);
		ImGui_ImplOpenGL3_Init("#version 130");
		return true;
	}

	void Window::shutdown() {
		if (!window_)return;

		ImGui_ImplGlfw_Shutdown();
		ImGui_ImplOpenGL3_Shutdown();
		ImPlot::DestroyContext();
		ImGui::DestroyContext();

		glfwDestroyWindow(window_);
		glfwTerminate();
		window_ = nullptr;
	}

	bool Window::isOpen() const {
		return window_ &&
			!glfwWindowShouldClose(window_) &&
			glfwGetKey(window_, GLFW_KEY_ESCAPE) != GLFW_PRESS;
	}

	void Window::beginFrame() {
		glfwPollEvents();
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();
	}

	void Window::endFrame() {
		ImGui::Render();

		int w = 0;
		int h = 0;
		glfwGetFramebufferSize(window_, &w, &h);
		glViewport(0, 0, w, h);
		glClearColor(clear_[0], clear_[1], clear_[2], 1.0f);

		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		glfwSwapBuffers(window_);
	}

	double Window::time() const{
		return glfwGetTime();
	}

	void Window::setClearColor(float r, float g, float b) {
		clear_[0] = r;
		clear_[1] = g;
		clear_[2] = b;
	}
}