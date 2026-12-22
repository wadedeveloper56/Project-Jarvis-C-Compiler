#pragma once

class IdeUi final
{
public:
	IdeUi() = default;
	IdeUi(const IdeUi&) = delete;
	IdeUi& operator=(const IdeUi&) = delete;

	bool Initialize();
	void Shutdown();
	void Draw();

private:
	void ApplyTheme();
	void DrawMenuBar();
	void DrawDockspace();
	void DrawSolutionExplorer();
	void DrawEditor();
	void DrawOutput();
	void DrawProblems();

	bool contextCreated_{};
};
