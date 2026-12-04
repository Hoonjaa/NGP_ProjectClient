#include "pch.h"
#include "Random.h"
#include "Player.h"
#include "Bullet.h"
#include "Ground.h"
#include "Timer.h"
#include "UIMgr.h"
#include "NetworkClient.h"
#include "Obstacle.h"

//--- 아래 5개 함수는 사용자 정의 함수임
void make_vertexShaders();
void make_fragmentShaders();
GLuint make_shaderProgram();
GLvoid drawScene();
GLvoid Reshape(int w, int h);
// 키보드 이벤트 처리 함수
GLvoid Keyboard(unsigned char key, int x, int y);
GLvoid KeyboardUp(unsigned char key, int x, int y);
GLvoid SpecialKeyboard(int key, int x, int y);
// 마우스 이벤트 처리 함수
GLvoid Mouse(int button, int state, int x, int y);
GLvoid Motion(int x, int y);
GLvoid PassiveMotion(int x, int y); // 추가: 마우스 버튼을 누르지 않은 상태에서의 움직임
GLvoid Win_to_GL_mouse(int x, int y, GLfloat& gl_x, GLfloat& gl_y);
// 타이머 함수
GLvoid TimerFunction(int value);
GLvoid MainLoop();
GLvoid Logic(double deltaTime);
GLvoid ReportNetworkStatus();
// 람다함수 설정
void SetLambdaFunctions();

// --------------여기부터 필요한 함수들 선언하는 구역-------------
// 뷰 및 투영 변환 행렬
GLvoid setViewPerspectiveMatrix();
glm::mat4 getViewPerspectiveMatrix();
glm::mat4 getThirdPersonViewMatrix();
// 변환 행렬 업데이트
GLvoid updateTransformMatrix();
// 1인칭/3인칭 전환 함수
GLvoid toggleViewMode();



//--- 필요한 변수 선언
GLuint shaderProgramID;													//--- 세이더 프로그램 이름
GLuint vertexShader;													//--- 버텍스 세이더 객체
GLuint fragmentShader;													//--- 프래그먼트 세이더 객체

// --------------여기부터 필요한 변수들 선언하는 구역-------------

GLint WindowWidth = 800, WindowHeight = 800;
//bool Timer = true; // 타이머 사용중
glm::mat4 Transform_matrix{ 1.0f };

// 플레이어 이동
bool key_w = false;
bool key_a = false;
bool key_s = false;
bool key_d = false;
bool reloadKeyDown = false;

// 플레이어 바라보는 방향 관련 변수
int centerX = 410, centerY = 400; // 화면 중앙 좌표
bool chatEnterDown = false; // Ignore Enter auto-repeat across chat mode changes.
bool firstMouse = true;
bool mouseWarped = false; // 마우스가 강제로 이동했는지 체크하는 플래그

// 타이머
Timer* logicTimer = nullptr;

//Cube* cube = nullptr; 예시임 포인터로 객체 선언
// 포인터로 하는 이유는 셰이더가 만들어지는 등 기본 세팅 코드가 먼저 작동해야 객체 생성가능
// 따라서 main 함수 안에서 new로 객체 생성
Player* player = nullptr;
Player* otherPlayer[2] = { nullptr }; // 다른 플레이어 객체
Ground* ground = nullptr;
Obstacle* obstacle = nullptr;
UIMgr* uiMgr = nullptr;
NetworkClient networkClient;
std::string serverAddress = "127.0.0.1";
std::string loginName;
// 스레드 함수 / 변수
bool ThreadIsCreated = false;

namespace {
	enum class GameState {
		Waiting,
		Countdown,
		Playing,
		Finished
	};
	GameState gameState = GameState::Waiting;
	bool restartVoteSent = false;
}
std::string winnerName;
using GameClock = std::chrono::steady_clock;
GameClock::time_point countdownEndsAt{};
GameClock::time_point gameNoticeEndsAt{};

std::string GetGameStatusText()
{
	const auto now = GameClock::now();

	if (gameState == GameState::Countdown) {
		const double remaining =
			std::chrono::duration<double>(countdownEndsAt - now).count();
		return std::to_string(remaining > 0.0
			? static_cast<int>(std::ceil(remaining))
			: 1);
	}

	if (gameState == GameState::Finished)
		return "WINNER : " + winnerName + "!!";

	if (now < gameNoticeEndsAt)
		return gameState == GameState::Playing ? "START" : "Countdown canceled";

	if (gameState == GameState::Waiting && networkClient.IsLoggedIn()) {
		int playerCount = 1; // 본인

		for (const auto* other : otherPlayer) {
			if (other && other->playerID >= 0)
				++playerCount;
		}

		return "Waiting for players... (" + std::to_string(playerCount) + "/3)";
	}

	return {};
}

char* filetobuf(const char* file)
{
	FILE* fptr;
	long length;
	char* buf;
	fptr = fopen(file, "rb");											// Open file for reading
	if (!fptr)															// Return NULL on failure
		return NULL;
	fseek(fptr, 0, SEEK_END);											// Seek to the end of the file
	length = ftell(fptr);												// Find out how many bytes into the file we are
	buf = (char*)malloc(length + 1);									// Allocate a buffer for the entire length of the file and a null terminator
	fseek(fptr, 0, SEEK_SET);											// Go back to the beginning of the file
	fread(buf, length, 1, fptr);										// Read the contents of the file in to the buffer
	fclose(fptr);														// Close the file
	buf[length] = 0;													// Null terminator
	return buf;															// Return the buffer
}
//--- 메인 함수
void main(int argc, char** argv)										//--- 윈도우 출력하고 콜백함수 설정
{
	//--- 윈도우 생성하기
	serverAddress = argc > 1 ? argv[1] : "127.0.0.1";
	for (;;) {
		std::cout << "Server IP (10글자 이내): " << std::flush;
		if (!std::getline(std::cin, serverAddress)) return;

		std::cout << "Player name (10글자 이내): " << std::flush;
		if (!std::getline(std::cin, loginName)) return;
		if (NetworkClient::IsValidPlayerName(loginName)) break;
		std::cout << "Invalid name. Enter 1-9 characters; a blank name is not allowed.\n";

	}
	glutInit(&argc, argv);
	glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA | GLUT_DEPTH);
	glutInitWindowPosition(0, 0);
	// Fall back to a usable window size if the configured value is zero.
	if (WindowWidth <= 0) WindowWidth = 800;
	if (WindowHeight <= 0) WindowHeight = 800;
	glutInitWindowSize(WindowWidth, WindowHeight);
	glutCreateWindow("Example1");
	glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
	//--- GLEW 초기화하기
	glewExperimental = GL_TRUE;
	glewInit();
	//--- 세이더 읽어와서 세이더 프로그램 만들기: 사용자 정의함수 호출
	make_vertexShaders();												//--- 버텍스 세이더 만들기
	make_fragmentShaders();												//--- 프래그먼트 세이더 만들기
	shaderProgramID = make_shaderProgram();
	//--- 세이더 프로그램 만들기
	glEnable(GL_DEPTH_TEST);
	glEnable(GL_CULL_FACE);
	glFrontFace(GL_CCW);


	// --------------기본 객체 생성 시 여기서 작업-------------
	// cube = new Cube(); 이런식
	player = new Player();
	player->setup(shaderProgramID);
	player->playerName = loginName;

	ground = new Ground();
	obstacle = new Obstacle();

	// 타이머 객체 생성
	logicTimer = new Timer(60, Logic);

	// UI 매니저 생성
	uiMgr = new UIMgr(&shaderProgramID, WindowWidth, WindowHeight, player);
	SetLambdaFunctions();

	networkClient.Connect(serverAddress.c_str(), PORT);
	ReportNetworkStatus();

	glutSetCursor(GLUT_CURSOR_CROSSHAIR);
	firstMouse = true;
	mouseWarped = true;
	glutWarpPointer(centerX, centerY);
	glutTimerFunc(16, TimerFunction, 1);
	setViewPerspectiveMatrix();
	glutDisplayFunc(drawScene);											//--- 출력 콜백 함수
	glutReshapeFunc(Reshape);
	glutKeyboardFunc(Keyboard);
	glutKeyboardUpFunc(KeyboardUp);
	glutSpecialFunc(SpecialKeyboard);
	glutMouseFunc(Mouse);
	glutMotionFunc(Motion);
	glutPassiveMotionFunc(PassiveMotion); // 추가: 마우스 버튼을 누르지 않은 상태에서의 움직임 감지
	glutIdleFunc(MainLoop);
	glutMainLoop();
	networkClient.Disconnect();
}

//--- 버텍스 세이더 객체 만들기
void make_vertexShaders()
{
	GLchar* vertexSource;
	//--- 버텍스 세이더 읽어 저장하고 컴파일 하기
	//--- filetobuf: 사용자정의 함수로 텍스트를 읽어서 문자열에 저장하는 함수
	vertexSource = filetobuf("vertex.glsl");
	vertexShader = glCreateShader(GL_VERTEX_SHADER);
	glShaderSource(vertexShader, 1, &vertexSource, NULL);
	glCompileShader(vertexShader);
	GLint result;
	GLchar errorLog[512];
	glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &result);
	if (!result)
	{
		glGetShaderInfoLog(vertexShader, 512, NULL, errorLog);
		std::cerr << "ERROR: vertex shader 컴파일 실패\n" << errorLog << std::endl;
		return;
	}
}

//--- 프래그먼트 세이더 객체 만들기
void make_fragmentShaders()
{
	GLchar* fragmentSource;
	//--- 프래그먼트 세이더 읽어 저장하고 컴파일하기
	fragmentSource = filetobuf("fragment.glsl");						// 프래그세이더 읽어오기
	fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
	glShaderSource(fragmentShader, 1, &fragmentSource, NULL);
	glCompileShader(fragmentShader);
	GLint result;
	GLchar errorLog[512];
	glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &result);
	if (!result)
	{
		glGetShaderInfoLog(fragmentShader, 512, NULL, errorLog);
		std::cerr << "ERROR: frag_shader 컴파일 실패\n" << errorLog << std::endl;
		return;
	}
}

//--- 세이더 프로그램 만들고 세이더 객체 링크하기
GLuint make_shaderProgram()
{
	GLint result;
	GLchar* errorLog = NULL;
	GLuint shaderID;
	shaderID = glCreateProgram();										//--- 세이더 프로그램 만들기
	glAttachShader(shaderID, vertexShader);								//--- 세이더 프로그램에 버텍스 세이더 붙이기
	glAttachShader(shaderID, fragmentShader);							//--- 세이더 프로그램에 프래그먼트 세이더 붙이기
	glLinkProgram(shaderID);											//--- 세이더 프로그램 링크하기
	glDeleteShader(vertexShader);										//--- 세이더 객체를 세이더 프로그램에 링크했음으로, 세이더 객체 자체는 삭제 가능
	glDeleteShader(fragmentShader);
	glGetProgramiv(shaderID, GL_LINK_STATUS, &result);					// ---세이더가 잘 연결되었는지 체크하기
	if (!result) {
		glGetProgramInfoLog(shaderID, 512, NULL, errorLog);
		std::cerr << "ERROR: shader program 연결 실패\n" << errorLog << std::endl;
		return false;
	}
	glUseProgram(shaderID);												//--- 만들어진 세이더 프로그램 사용하기
	//--- 여러 개의 세이더프로그램 만들 수 있고, 그 중 한개의 프로그램을 사용하려면
	//--- glUseProgram 함수를 호출하여 사용 할 특정 프로그램을 지정한다.
	//--- 사용하기 직전에 호출할 수 있다.
	return shaderID;
}

//--- 출력 콜백 함수
GLvoid drawScene()														//--- 콜백 함수: 그리기 콜백 함수
{
	glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glUseProgram(shaderProgramID);
	glPointSize(5.0);

	// 이 model 같은 경우엔 프래그먼트 셰이더에서 조명 계산할 때 필요함
	// 뷰, 투영 제외한 월드 좌표계만 변환 행렬한거임
	// 일단은 단위 행렬로 설정해야 해서 이렇게 둘거임
	// 추후에 객체의 draw함수에서 별도로 설정해줄 것
	// 설정이 끝나면 아래 3줄 코드는 삭제해도 무방함.


	// 조명 관련 uniform 변수들 설정
	unsigned int lightPosLocation = glGetUniformLocation(shaderProgramID, "lightPos"); //--- lightPos 값 전달: (0.0, 0.0, 5.0);
	glUniform3f(lightPosLocation, 0.0f, 10.0f, 0.0f);
	unsigned int lightColorLocation = glGetUniformLocation(shaderProgramID, "lightColor"); //--- lightColor 값 전달: (1.0, 1.0, 1.0) 백색
	glUniform3f(lightColorLocation, 1.0f, 1.0f, 1.0f);

	// ----------------여기서 객체 그리기--------------------
	// cube->draw(shaderProgramID, Transform_matrix); 이런식
	// cube 내부에서 유니폼 변수를 바꿔주기 위해 shaderProgramID 전달
	// cube 내부에서 최종 변환 행렬을 설정해야하기 때문에 Transform_matrix 전달
	// 현재 Transform_matrix는 뷰 및 투영 변환 행렬임

	// 결과적으론 cube->draw(shaderProgramID, Transform_matrix); 함수 하나 만으로 애니메이션까지 다 처리 가능하게
	glm::mat4 viewMatrix;
	glm::vec3 viewPos;

	if (player) {
		if (player->isFirstPersonMode()) {
			viewMatrix = player->getFirstPersonViewMatrix();
		}
		else {
			viewMatrix = player->getThirdPersonViewMatrix();
		}
		viewPos = player->getPosition() + glm::vec3(0.0f, 0.7f, 0.0f); // 카메라 위치 (조명용임 실제로 바꾸는건 Player_body로)
	}

	// viewPos uniform 설정
	unsigned int viewPosLocation = glGetUniformLocation(shaderProgramID, "viewPos");
	glUniform3f(viewPosLocation, viewPos.x, viewPos.y, viewPos.z);

	// 투영 행렬
	glm::mat4 projection = glm::perspective(glm::radians(70.0f), 1.0f, 0.1f, 100.0f);
	glm::mat4 viewProjectionMatrix = projection * viewMatrix;
	
	GLint hitTimeLocation = glGetUniformLocation(shaderProgramID, "hitTime");
	GLint isInvincibleLocation = glGetUniformLocation(shaderProgramID, "isInvincible");
	
	if (player && player->isAlive) {
		glUniform1i(hitTimeLocation, player->hit_time > 0.0f);
		glUniform1i(isInvincibleLocation, player->invincible);

		player->render(viewProjectionMatrix);

		glUniform1i(hitTimeLocation, 0);
		glUniform1i(isInvincibleLocation, 0);
	}

	for (auto* other : otherPlayer) {
		if (other && other->isAlive) {
			glUniform1i(hitTimeLocation, other->hit_time > 0.0f);
			glUniform1i(isInvincibleLocation, other->invincible);

			if (other->invincible)
				glUniform1f(isInvincibleLocation, true);
			else
				glUniform1f(isInvincibleLocation, false);

			if (other->playerID >= 0) other->render(viewProjectionMatrix);
			glUniform1i(hitTimeLocation, 0);
			glUniform1i(isInvincibleLocation, 0);
		}
	}
	
	
	ground->draw(shaderProgramID, glm::mat4(1.0f), viewProjectionMatrix);
	obstacle->draw(shaderProgramID, glm::mat4(1.0f), viewProjectionMatrix);

	if (player) player->drawBullet(shaderProgramID, viewProjectionMatrix);
	for (auto* other : otherPlayer) {
		if (other) other->drawBullet(shaderProgramID, viewProjectionMatrix);
	}

	// 디버그: 바운딩 박스 그리기
	glUseProgram(0); // 셰이더 비활성화
	glMatrixMode(GL_PROJECTION);
	glLoadMatrixf(glm::value_ptr(projection));
	glMatrixMode(GL_MODELVIEW);
	glLoadMatrixf(glm::value_ptr(viewMatrix));
	
	// 총알 바운딩 박스
	//for (auto* bullet : bullets) {
	//	if (bullet) {
	//		bullet->get_bb().drawDebug();
	//	}
	//}
	
	glUseProgram(shaderProgramID); // 셰이더 다시 활성화

	// ============= UI 렌더링 시작 =============
	// 셰이더 프로그램 비활성화
	glUseProgram(0);
	
	// 투영 및 모델뷰 행렬을 2D 모드로 전환
	uiMgr->Draw(GetGameStatusText());

	glutSwapBuffers();
}
//--- 다시그리기 콜백 함수
GLvoid Reshape(int w, int h)											//--- 콜백 함수: 다시 그리기 콜백 함수
{
	glViewport(0, 0, w, h);
	WindowWidth = w;
	WindowHeight = h;
	if (uiMgr) uiMgr->Resize(w, h);
	centerX = w / 2 + 10;
	centerY = h / 2;
}

GLvoid Motion(int x, int y) {
	if (uiMgr && uiMgr->IsChatting()) return;

	// 마우스가 강제로 이동된 경우 무시
	if (mouseWarped) {
		mouseWarped = false;
		return;
	}

	if (firstMouse) {
		firstMouse = false;
		return;
	}

	// 1인칭 모드에서만 처리
	if (player && player->isFirstPersonMode()) {

		float deltaX = x - centerX;
		float deltaY = y - centerY;

		// 델타가 너무 작으면 무시 (노이즈 제거)
		if (abs(deltaX) < 1 && abs(deltaY) < 1) {
			return;
		}

		player->handleMouseMovement(deltaX, deltaY);

		// 마우스를 화면 중앙으로 다시 이동
		mouseWarped = true;
		glutWarpPointer(centerX, centerY);
		glutPostRedisplay();
	}
	glutPostRedisplay();
}

GLvoid PassiveMotion(int x, int y) {
	if (uiMgr && uiMgr->IsChatting()) return;

	// 마우스가 강제로 이동된 경우 무시
	if (mouseWarped) {
		mouseWarped = false;
		return;
	}

	if (firstMouse) {
		firstMouse = false;
		return;
	}

	// 1인칭 모드에서만 처리
	if (player && player->isFirstPersonMode()) {
		float deltaX = x - centerX;
		float deltaY = y - centerY;

		// 델타가 너무 작으면 무시 (노이즈 제거)
		if (abs(deltaX) < 1 && abs(deltaY) < 1) {
			return;
		}

		player->handleMouseMovement(deltaX, deltaY);

		// 마우스를 화면 중앙으로 다시 이동
		mouseWarped = true;
		glutWarpPointer(centerX, centerY);
		glutPostRedisplay();
	}
}

GLvoid Mouse(int button, int state, int x, int y) {
	if (uiMgr && uiMgr->IsChatting()) return;

	GLfloat gl_x, gl_y;
	Win_to_GL_mouse(x, y, gl_x, gl_y);
	if (button == GLUT_LEFT_BUTTON && state == GLUT_DOWN /* && networkClient.IsLoggedIn()*/) {
		if (player && player->canFire && player->bulletCount > 0 && gameState == GameState::Playing) {
			// 총구 위치에서 총알 생성
			glm::vec3 muzzlePos = player->getMuzzlePosition();
			glm::vec3 fireDir = player->getFireDirection();

			// 총알 생성
			if (networkClient.C2S_SendShootInfo(muzzlePos, fireDir, player->playerID)) {
				player->addBullet(muzzlePos, glm::vec3(0.0f, 0.8f, 0.0f));
				--player->bulletCount;
			}

			std::cout << "총알 발사! 남은 총알: " << player->bulletCount << std::endl;
		}
	}
	if (button == GLUT_LEFT_BUTTON && state == GLUT_UP) {

	}
	glutPostRedisplay();
}

GLvoid Win_to_GL_mouse(int x, int y, GLfloat& gl_x, GLfloat& gl_y) {
	gl_x = (x / (float)WindowWidth) * 2.0f - 1.0f;
	gl_y = 1.0f - (y / (float)WindowHeight) * 2.0f;
}

GLvoid Keyboard(unsigned char key, int x, int y)
{
	// Route chat input before gameplay shortcuts, including Q and R.
	if (key == 13) {
		if (chatEnterDown) return;
		chatEnterDown = true;
	}
	if (uiMgr && uiMgr->IsChatting()) {
		uiMgr->HandleChatKey(key);
		if (!uiMgr->IsChatting() && player && player->isFirstPersonMode()) {
			glutSetCursor(GLUT_CURSOR_CROSSHAIR);
			firstMouse = false;
			mouseWarped = true;
			glutWarpPointer(centerX, centerY);
		}
		glutPostRedisplay();
		return;
	}
	if (key == 13 && uiMgr) {
		key_w = key_a = key_s = key_d = false;
		uiMgr->BeginChat();
		glutSetCursor(GLUT_CURSOR_LEFT_ARROW);
		glutPostRedisplay();
		return;
	}

	switch (key) {
	case 'q':
		glutLeaveMainLoop();
		break;
	case 'h':
		if (glIsEnabled(GL_DEPTH_TEST))
			glDisable(GL_DEPTH_TEST);
		else
			glEnable(GL_DEPTH_TEST);
		break;
	case 'u':
		if (glIsEnabled(GL_CULL_FACE))
			glDisable(GL_CULL_FACE);
		else
			glEnable(GL_CULL_FACE);
		break;
	case 'c':
		if (player) {
			player->toggleViewMode();
			// 1인칭 모드로 전환할 때 마우스를 중앙에 위치
			if (player->isFirstPersonMode()) {
				glutSetCursor(GLUT_CURSOR_CROSSHAIR);
				glutWarpPointer(centerX, centerY);
				firstMouse = true;
				mouseWarped = true;
			}
		}
		break;
	case 'w':
		key_w = true;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 'a':
		key_a = true;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 's':
		key_s = true;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 'd':
		key_d = true;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 'g':
	case 'G':
		if (gameState == GameState::Finished && !restartVoteSent)
			restartVoteSent = networkClient.C2S_SendRestartVote();
		break;
	case 'r':
		if (reloadKeyDown || gameState == GameState::Finished) break;
		reloadKeyDown = true;
		if (player && player->isAlive && !player->is_reloading) {
			player->is_reloading = true;
			player->canFire = false;
			if (networkClient.IsLoggedIn()) networkClient.C2S_SendReloading();
		}
		break;
	}
	glutPostRedisplay();
}

GLvoid KeyboardUp(unsigned char key, int x, int y) {
	if (key == 13) chatEnterDown = false;
	if (key == 'r' || key == 'R') reloadKeyDown = false;
	switch (key) {
	case 'w':
		key_w = false;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 'a':
		key_a = false;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 's':
		key_s = false;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	case 'd':
		key_d = false;
		if (player && gameState != GameState::Finished)
			networkClient.C2S_SendMoveInfo(player->playerID, key_w, key_a, key_s, key_d);
		break;
	}
	glutPostRedisplay();
}

GLvoid SpecialKeyboard(int key, int x, int y)
{
	switch (key) {
	
	}
	glutPostRedisplay();
}

GLvoid TimerFunction(int value)
{
}

GLvoid setViewPerspectiveMatrix() {
	glm::vec3 eye = glm::vec3(0.0f, 10.0f, 20.0f);
	unsigned int viewPosLocation = glGetUniformLocation(shaderProgramID, "viewPos");
	glUniform3f(viewPosLocation, eye.x, eye.y, eye.z);

	glm::mat4 view = glm::lookAt(eye,
		glm::vec3(0.0f, 0.0f, 0.0f),
		glm::vec3(0.0f, 1.0f, 0.0f));
	glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1.0f, 0.1f, 100.0f);

	Transform_matrix = projection * view;
	updateTransformMatrix();
}

glm::mat4 getViewPerspectiveMatrix() {
	glm::vec3 eye = glm::vec3(0.0f, 10.0f, 20.0f);
	unsigned int viewPosLocation = glGetUniformLocation(shaderProgramID, "viewPos");
	glUniform3f(viewPosLocation, eye.x, eye.y, eye.z);

	glm::mat4 view = glm::lookAt(eye,
		glm::vec3(0.0f, 0.0f, 0.0f),
		glm::vec3(0.0f, 1.0f, 0.0f));
	glm::mat4 projection = glm::perspective(glm::radians(45.0f), 1.0f, 0.1f, 100.0f);

	return projection * view;
}

GLvoid updateTransformMatrix() {
	unsigned int modelLocation = glGetUniformLocation(shaderProgramID, "Transform");
	glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(Transform_matrix));
}

glm::mat4 getThirdPersonViewMatrix() {
	glm::vec3 eye = glm::vec3(0.0f, 10.0f, 20.0f);
	glm::vec3 center = glm::vec3(0.0f, 0.0f, 0.0f);
	glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);

	return glm::lookAt(eye, center, up);
}

GLvoid toggleViewMode() {
	if (player) {
		player->toggleViewMode();
		// 1인칭 모드로 전환할 때 마우스를 중앙에 위치
		if (player->isFirstPersonMode()) {
			glutSetCursor(GLUT_CURSOR_CROSSHAIR);
			glutWarpPointer(centerX, centerY);
			firstMouse = true;
			mouseWarped = true;
		}
	}
}

GLvoid MainLoop()
{
	if (networkClient.GetState() == NetworkClient::State::Failed) {
		std::cout << "로그인 실패" << std::endl;
		glutLeaveMainLoop();
		return;
	}
	const auto previousState = networkClient.GetState();
	networkClient.Update();
	if (networkClient.GetState() != previousState) ReportNetworkStatus();
	logicTimer->Update();
	glutPostRedisplay();
}

GLvoid Logic(double deltaTime)
{
	//플레이어
	if (player&& player->isAlive ) {
		if (!uiMgr || !uiMgr->IsChatting() && player->isAlive) {
			// player->processMovement(key_w, key_a, key_s, key_d);
			if (gameState != GameState::Finished && player->isFirstPersonMode()) {
				const glm::vec3 dir = player->getFireDirection();
				const float pitch = std::atan2(dir.y, std::hypot(dir.x, dir.z));
				const float yaw = std::atan2(dir.z, dir.x);

				networkClient.C2S_SendForwardInfo(pitch, yaw);
			}
		}
		player->reload();
		player->Swing();
	}
	if (player && player->hit_time > 0.0f) {
		if (player->hit_time < deltaTime) {
			player->hit_time = 0.0f;
		}
		else {
			player->hit_time -= deltaTime;
		};
	}
	for (auto* other : otherPlayer) {
		if (!other) continue;
		if (other->isAlive && other->hit_time > 0.0f) {
			if (other->hit_time < deltaTime) {
				other->hit_time = 0.0f;
			}
			else {
				other->hit_time -= deltaTime;
			};
		}
		if (other->isAlive) other->UpdateReloadAnimation();
		other->Swing();
	}

	uiMgr->Update(deltaTime);
	// 확인용 없애도 된다.
	std::cout << "Logic TPS: " << logicTimer->GetTPS() << std::endl;
}
// Report only connection state changes, rather than printing every frame.
GLvoid ReportNetworkStatus()
{
	std::string message;
	switch (networkClient.GetState()) {
	case NetworkClient::State::Connecting:
		message = "[Network] Connecting to " + serverAddress + ":" + std::to_string(PORT) + "...";
		break;
	case NetworkClient::State::Connected:
		if (networkClient.C2S_SendLoginInfo(loginName)) {
			message = "[Login] Connected. Logging in as " + loginName + "...";
		}
		else {
			message = "[Login] Could not queue the login request (Winsock " +
				std::to_string(networkClient.GetLastError()) + ").";
		}
		break;
	case NetworkClient::State::Failed:
		if (player) player->SetPlayerID(-1);
		for (auto*& other : otherPlayer) {
			delete other;
			other = nullptr;
		}
		message = "[Network] Connection failed (Winsock " +
			std::to_string(networkClient.GetLastError()) + "). Check the server IP and port.";
		break;
	default:
		return;
	}
	std::cout << message << std::endl;
	if (uiMgr) uiMgr->AddChatMessage(message);
}
void SetLambdaFunctions()
{
	uiMgr->onChatSubmit = [](const std::string& message) {
		if (!networkClient.IsLoggedIn()) {
			uiMgr->AddChatMessage("[Login] Chat is available after login completes.");
			return false;
		}
		if (networkClient.C2S_SendChatInfo(message, player->playerID)) return true;
		if (networkClient.GetState() != NetworkClient::State::Connected) {
			uiMgr->AddChatMessage("[Network] Chat not sent: server is not connected.");
		}
		else {
			uiMgr->AddChatMessage("[Network] Chat not queued (error " +
				std::to_string(networkClient.GetLastError()) + "). Please try again.");
		}
		return false;
		};

	networkClient.onLoginResult = [](short playerId, float x, float z) {
		player->SetPosition(glm::vec3(x, player->getPosition().y, z));
		player->SetPlayerID(playerId);
		const std::string message = "[Login] Logged in as " + player->playerName +
			" (ID " + std::to_string(playerId) + ").";
		std::cout << message << '\n';
		if (uiMgr) uiMgr->AddChatMessage(message);
		};

	networkClient.onOtherLogin = [](short playerId, const std::string& name, float x, float z) {
		Player* target = nullptr;
		for (auto* other : otherPlayer) {
			if (other && other->playerID == playerId) {
				target = other;
				break;
			}
		}
		if (!target) {
			for (auto*& other : otherPlayer) {
				if (other) continue;
				other = new Player();
				other->setup(shaderProgramID);
				target = other;
				break;
			}
		}
		if (!target) return;
		target->SetPosition(glm::vec3(x, target->getPosition().y, z));
		target->SetPlayerID(playerId);
		target->playerName = name;
		if (uiMgr) uiMgr->AddChatMessage("[Login] " + name + " (ID " +
			std::to_string(playerId) + ") is connected.");
		};

	networkClient.onOtherLogout = [](short playerId) {
		for (auto*& other : otherPlayer) {
			if (!other || other->playerID != playerId) continue;
			delete other;
			other = nullptr;
			return;
		}
	};

	networkClient.onChatReceived = [](short playerId, const std::string& message) {
		if (uiMgr) {
			std::string name = "Player " + std::to_string(playerId);
			for (const auto* other : otherPlayer) {
				if (other && other->playerID == playerId) {
					name = other->playerName;
					break;
				}
			}
			uiMgr->AddChatMessage(name + ": " + message);
		}
		};

	networkClient.onOtherMoveReceived = [](short playerId, const float x, const float z) {

		if (player && player->playerID == playerId) {
			player->SetPosition(glm::vec3(x, player->getPosition().y, z));
			return;
		}
		for (auto* other : otherPlayer) {
			if (other && other->playerID == playerId) {
				other->SetPosition(glm::vec3(x, other->getPosition().y, z));
				return;
			}
		}
	};

	networkClient.onHitInfo = [](short playerId, int HP) {
		if (player && player->playerID == playerId) {
			player->hit_time = 0.2f; // 0.2초 동안 빨간색으로 표시
			player->HP = HP;
		}
		else {
			for (auto* other : otherPlayer) {
				if (other && other->playerID == playerId) {
					other->hit_time = 0.2f; // 0.2초 동안 빨간색으로 표시
					other->HP = HP;
					return;
				}
			}
		}
	};

	networkClient.onDeathInfo = [](short playerid, short killerid)
	{
		std::string kill;
		std::string killed;
		if (player && player->playerID == playerid) {
			player->isAlive = false;
			player->canFire = false;
			player->ResetReloadAnimation();
			player->HP = 0;
			killed = player->playerName;
		}
		else {
			for (auto* other : otherPlayer) {
				if (other && other->playerID == playerid) {
					other->isAlive = false;
					other->canFire = false;
					other->ResetReloadAnimation();
					other->HP = 0;
					killed = other->playerName;
				}
			}
		}
		if (player && player->playerID == killerid) {
			kill = player->playerName;
		}
		else
		{
			for (auto* other : otherPlayer) {
				if (other && other->playerID == killerid) {
					kill = other->playerName;
				}
			}
		}
		if (uiMgr && !kill.empty() && !killed.empty()) {
			uiMgr->AddKillLogMessage(kill + " killed " + killed);
		}
	};

	networkClient.onRespawnInfo = [](short playerid, const float x, const float z)
	{
		if (player && player->playerID == playerid) {
			player->isAlive = true;
			player->invincible = true;
			player->canFire = true;
			player->hit_time = 0.0f;
			player->HP = 200;
			player->bulletCount = 30;
			player->ResetReloadAnimation();
			player->SetPosition(glm::vec3(x, player->getPosition().y, z));
		}
		else {
			for (auto* other : otherPlayer) {
				if (other && other->playerID == playerid) {
					other->isAlive = true;
					other->invincible = true;
					other->canFire = true;
					other->hit_time = 0.0f;
					other->HP = 100;
					other->SetPosition(glm::vec3(x, other->getPosition().y, z));
					return;
				}
			}
		}
	};

	networkClient.onInvincibilityReleaseInfo = [](short playerid)
	{
		if (player && player->playerID == playerid) {
			player->invincible = false;
		}
		else {
			for (auto* other : otherPlayer) {
				if (other && other->playerID == playerid) {
					other->invincible = false;
					return;
				}
			}
		}
	};
	networkClient.onOtherForwardReceived = [](short playerId, const float pitch, const float yaw) {
		for (auto* other : otherPlayer) {
			if (other && other->playerID == playerId) {
				other->setForwardDirection(pitch, yaw);
				return;
			}
		}
	};

	networkClient.onOtherReloading = [](short playerId) {
		for (auto* other : otherPlayer) {
			if (other && other->playerID == playerId && other->isAlive) {
				other->is_reloading = true;
				return;
			}
		}
	};

	networkClient.onOtherShootInfoReceived = [](short playerId, const glm::vec3 pos) {
		for (auto* other : otherPlayer) {
			if (other && other->playerID == playerId) {
				other->addBullet(pos, glm::vec3(1.0f, 0.0f, 0.0f));
				return;
			}
		}
	};

	networkClient.onBulletMoveInfoReceived = [](short playerId, const unsigned int index, const glm::vec3 pos) {
		Player* owner = nullptr;

		if (player && player->playerID == playerId) {
			owner = player;
		}
		else {
			for (auto* other : otherPlayer) {
				if (other && other->playerID == playerId) {
					owner = other;
					break;
				}
			}
		}

		if (!owner || index >= owner->bullets.size()) {
			return;
		}

		if (Bullet* bullet = owner->bullets[index]) {
			bullet->SetPosition(pos);
		}
	};

	networkClient.onBulletDeleteInfoReceived = [](short playerId, const unsigned int index) {
		Player* owner = nullptr;

		if (player && player->playerID == playerId) {
			owner = player;
		}
		else {
			for (auto* other : otherPlayer) {
				if (other && other->playerID == playerId) {
					owner = other;
					break;
				}
			}
		}

		if (!owner || index >= owner->bullets.size()) {
			return;
		}

		auto& bullets = owner->bullets;
		auto it = bullets.begin() + index;
		delete* it;
		bullets.erase(it);
	};

	networkClient.onGameStateReceived = [](unsigned char state) {
		const auto nextState = static_cast<GameState>(state);
		if (nextState == gameState)
			return;

		const bool restarting = gameState == GameState::Finished && nextState == GameState::Countdown;
		gameState = nextState;
		const auto now = GameClock::now();

		if (restarting) {
			winnerName.clear();
			restartVoteSent = false;
			key_w = key_a = key_s = key_d = false;
			if (player) player->ResetForNewRound();
			for (auto* other : otherPlayer) {
				if (other) other->ResetForNewRound();
			}
			uiMgr->ClearRoundStatus();
		}

		if (gameState == GameState::Countdown) {
			countdownEndsAt = now + std::chrono::seconds(3);
			return;
		}

		gameNoticeEndsAt = now + std::chrono::seconds(1);
	};
	networkClient.onGameEndReceived = [](short, const std::string& name) {
		winnerName = name;
		gameState = GameState::Finished;
		restartVoteSent = false;
	};
	networkClient.onRestartVoteReceived = [](unsigned char votes, unsigned char requiredVotes) {
		if (gameState == GameState::Finished)
			uiMgr->SetRestartVote(votes, requiredVotes);
	};
}