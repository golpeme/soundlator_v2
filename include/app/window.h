/**
 * @file window.h
 * @brief Window module of soundlator, a thin layer over GLFW, OpenGL 3 and Dear ImGui
 *
 *
 * @details
 * Owns the GLFW window, its OpenGL context and the Dear ImGui / ImPlot contexts,
 * so the rest of the app only has to build its UI between beginFrame() and endFrame()
 *
 * @note Only one Window can exist at a time: init() and shutdown() call
 * glfwInit() and glfwTerminate(), which are global to the process
 *
 * @author Manuel golpe <golpeme@esat-alumni.com>
 * @date 2026
 */
#pragma once

struct GLFWwindow;



namespace app {
	/**
	 * @brief Application window: owns the GLFW window, the OpenGL context and the ImGui backend
	 *
	 * @details
	 * Use example:
	 * @code
	 * app::Window window;
	 * if (!window.init(1280, 720, "soundlator")) { return 1; }
	 *
	 * while (window.isOpen()) {
	 *     window.beginFrame();
	 *     ImGui::Begin("Mixer");
	 *     // ...widgets
	 *     ImGui::End();
	 *     window.endFrame();
	 * }
	 * window.shutdown();
	 * @endcode
	 *
	 * The class cannot be copied because it owns the GLFW window and the ImGui contexts
	 */
	class Window {
	public:
		/**
		 * @brief Builds an unitialised window. Always call init() before using it
		 */
		Window() = default;
		/**
		 * @brief Deleted, the window owns GLFW and ImGui resources so it cannot be copied
		 */
		Window(const Window&) = delete;
		/**
		 * @brief Deleted, the window owns GLFW and ImGui resources so it cannot be copied
		 */
		Window& operator=(const Window&) = delete;
		/**
		 * @brief Calls shutdown(), this way forgetting to call shutdown remains memory safe
		 */
		~Window();

		/**
		 * @brief Creates the window with an OpenGL 3.0 context, enables vsync and sets up ImGui and ImPlot
		 * @param width Window width in pixels
		 * @param height Window height in pixels
		 * @param title Text shown in the title bar
		 * @return true on success, false if GLFW or the window creation failed
		 */
		bool init(int width, int height, const char* title);

		/**
		 * @brief Destroys the ImGui/ImPlot contexts and the window, then terminates GLFW
		 * @details Safe to call several times or on an uninitialised window: it does nothing then
		 */
		void shutdown();

		/**
		 * @brief Whether the main loop should keep running
		 * @return false if the window was never created, the user closed it or ESC is pressed
		 */
		bool isOpen() const;

		/**
		 * @brief Starts a new frame: polls input events and opens a new ImGui frame
		 * @details Every ImGui call of the frame has to go between beginFrame() and endFrame()
		 */
		void beginFrame();

		/**
		 * @brief Ends the frame: clears the screen, renders ImGui and swaps buffers
		 * @details Blocks until the next vertical sync, since vsync is enabled in init()
		 */
		void endFrame();

		/**
		 * @brief Time since GLFW was initialised
		 * @return Seconds, useful for computing the dt passed to snd::Audio::update()
		 */
		double time() const;

		/**
		 * @brief Sets the background colour used when clearing the screen in endFrame()
		 * @param r Red component [0, 1]
		 * @param g Green component [0, 1]
		 * @param b Blue component [0, 1]
		 */
		void setClearColor(float r, float g, float b);

	private:
		GLFWwindow* window_ = nullptr; ///< GLFW window handle, nullptr when not initialised
		float clear_[3] = { 0.1f, 0.1f, 0.1f }; ///< Clear colour (RGB) used in endFrame()
	};
} //namespace app