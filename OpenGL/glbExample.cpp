#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <tiny_gltf.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

struct GltfVertex
{
  glm::vec3 position;
  glm::vec3 normal;
  glm::vec2 texcoord;
};

GLuint compileShader(GLenum type, const char *path)
{
  FILE *file = fopen(path, "rb");
  if (!file) throw std::runtime_error(std::string("Unable to open shader: ") + path);
  std::fseek(file, 0, SEEK_END);
  long size = std::ftell(file);
  std::rewind(file);
  std::string source(static_cast<size_t>(size), '\0');
  std::fread(source.data(), 1, source.size(), file);
  std::fclose(file);

  const char *sourcePointer = source.c_str();
  const GLint sourceLength = static_cast<GLint>(source.size());
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &sourcePointer, &sourceLength);
  glCompileShader(shader);
  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (compiled != GL_TRUE) {
    GLint logLength = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
    std::string log(static_cast<size_t>(std::max(logLength, 1)), '\0');
    glGetShaderInfoLog(shader, logLength, nullptr, log.data());
    throw std::runtime_error(std::string("Shader compilation failed: ") + log);
  }
  return shader;
}

GLuint createProgram(const std::string &assetDirectory)
{
  GLuint vertexShader = compileShader(GL_VERTEX_SHADER, (assetDirectory + "/glb.vert").c_str());
  GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, (assetDirectory + "/glb.frag").c_str());
  GLuint program = glCreateProgram();
  glAttachShader(program, vertexShader);
  glAttachShader(program, fragmentShader);
  glLinkProgram(program);
  glDeleteShader(vertexShader);
  glDeleteShader(fragmentShader);
  GLint linked = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &linked);
  if (linked != GL_TRUE) {
    GLint logLength = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
    std::string log(static_cast<size_t>(std::max(logLength, 1)), '\0');
    glGetProgramInfoLog(program, logLength, nullptr, log.data());
    throw std::runtime_error(std::string("Shader link failed: ") + log);
  }
  return program;
}

const unsigned char *accessorData(const tinygltf::Model &model, const tinygltf::Accessor &accessor)
{
  const tinygltf::BufferView &view = model.bufferViews[accessor.bufferView];
  const tinygltf::Buffer &buffer = model.buffers[view.buffer];
  return buffer.data.data() + view.byteOffset + accessor.byteOffset;
}

uint32_t readIndex(const unsigned char *data, int componentType)
{
  if (componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
    return *reinterpret_cast<const uint16_t *>(data);
  if (componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
    return *reinterpret_cast<const uint32_t *>(data);
  return *reinterpret_cast<const uint8_t *>(data);
}

float readFloat(const unsigned char *data, int offset)
{
  float value;
  std::memcpy(&value, data + offset, sizeof(value));
  return value;
}

glm::mat4 nodeMatrix(const tinygltf::Node &node)
{
  if (!node.matrix.empty()) {
    glm::mat4 result;
    for (int column = 0; column < 4; ++column)
      for (int row = 0; row < 4; ++row)
        result[column][row] = static_cast<float>(node.matrix[column * 4 + row]);
    return result;
  }
  glm::vec3 translation(0.0f);
  glm::quat rotation(1.0f, 0.0f, 0.0f, 0.0f);
  glm::vec3 scale(1.0f);
  if (!node.translation.empty()) translation = glm::vec3(node.translation[0], node.translation[1], node.translation[2]);
  if (!node.rotation.empty()) rotation = glm::quat(static_cast<float>(node.rotation[3]), static_cast<float>(node.rotation[0]), static_cast<float>(node.rotation[1]), static_cast<float>(node.rotation[2]));
  if (!node.scale.empty()) scale = glm::vec3(node.scale[0], node.scale[1], node.scale[2]);
  return glm::translate(glm::mat4(1.0f), translation) * glm::mat4(rotation) * glm::scale(glm::mat4(1.0f), scale);
}

void addMesh(const tinygltf::Model &model, int meshIndex, const glm::mat4 &world, std::vector<GltfVertex> &vertices)
{
  const tinygltf::Mesh &mesh = model.meshes[meshIndex];
  for (const tinygltf::Primitive &primitive : mesh.primitives) {
    if (primitive.mode != TINYGLTF_MODE_TRIANGLES) continue;
    const auto positionIt = primitive.attributes.find("POSITION");
    if (positionIt == primitive.attributes.end()) continue;
    const tinygltf::Accessor &positionAccessor = model.accessors[positionIt->second];
    const unsigned char *positionData = accessorData(model, positionAccessor);

    const auto normalIt = primitive.attributes.find("NORMAL");
    const tinygltf::Accessor *normalAccessor = normalIt == primitive.attributes.end() ? nullptr : &model.accessors[normalIt->second];
    const unsigned char *normalData = normalAccessor ? accessorData(model, *normalAccessor) : nullptr;

    const auto texcoordIt = primitive.attributes.find("TEXCOORD_0");
    const tinygltf::Accessor *texcoordAccessor = texcoordIt == primitive.attributes.end() ? nullptr : &model.accessors[texcoordIt->second];
    const unsigned char *texcoordData = texcoordAccessor ? accessorData(model, *texcoordAccessor) : nullptr;

    const auto appendVertex = [&](uint32_t index) {
      const unsigned char *position = positionData + index * 12;
      glm::vec3 normal(0.0f, 1.0f, 0.0f);
      if (normalAccessor && index < normalAccessor->count)
        normal = glm::vec3(readFloat(normalData, index * 12), readFloat(normalData, index * 12 + 4), readFloat(normalData, index * 12 + 8));
      glm::vec2 texcoord(0.0f);
      if (texcoordAccessor && index < texcoordAccessor->count)
        texcoord = glm::vec2(readFloat(texcoordData, index * 8), readFloat(texcoordData, index * 8 + 4));
      glm::vec3 localPosition(readFloat(position, 0), readFloat(position, 4), readFloat(position, 8));
      glm::vec3 worldPosition = glm::vec3(world * glm::vec4(localPosition, 1.0f));
      glm::vec3 worldNormal = glm::normalize(glm::mat3(glm::transpose(glm::inverse(world))) * normal);
      vertices.push_back({ worldPosition, worldNormal, texcoord });
    };

    if (primitive.indices < 0) {
      for (size_t index = 0; index < positionAccessor.count; ++index)
        appendVertex(static_cast<uint32_t>(index));
    } else {
      const tinygltf::Accessor &indexAccessor = model.accessors[primitive.indices];
      const tinygltf::BufferView &indexView = model.bufferViews[indexAccessor.bufferView];
      const tinygltf::Buffer &indexBuffer = model.buffers[indexView.buffer];
      const unsigned char *indexData = indexBuffer.data.data() + indexView.byteOffset + indexAccessor.byteOffset;
      size_t indexStride = indexView.byteStride ? indexView.byteStride : (indexAccessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ? 2 : 4);
      for (size_t index = 0; index < indexAccessor.count; ++index)
        appendVertex(readIndex(indexData + index * indexStride, indexAccessor.componentType));
    }
  }
}

void visitNodes(const tinygltf::Model &model, int nodeIndex, const glm::mat4 &parent, std::vector<GltfVertex> &vertices)
{
  const tinygltf::Node &node = model.nodes[nodeIndex];
  glm::mat4 world = parent * nodeMatrix(node);
  if (node.mesh >= 0) addMesh(model, node.mesh, world, vertices);
  for (int child : node.children) visitNodes(model, child, world, vertices);
}

GLuint loadTexture(const tinygltf::Model &model)
{
  GLuint texture = 0;
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  if (!model.images.empty()) {
    const tinygltf::Image &image = model.images[0];
    GLenum format = image.component == 4 ? GL_RGBA : GL_RGB;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, format, image.width, image.height, 0, format, GL_UNSIGNED_BYTE, image.image.data());
  } else {
    unsigned char white[] = { 255, 255, 255, 255 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glGenerateMipmap(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, 0);
  return texture;
}

int main()
{
  tinygltf::Model model;
  tinygltf::TinyGLTF loader;
  std::string error;
  std::string warning;
  const std::string assetDirectory = OPENGL_ASSET_DIR;
  const std::string modelPath = assetDirectory + "/don_quixote_plushie.glb";
  if (!loader.LoadBinaryFromFile(&model, &error, &warning, modelPath))
    throw std::runtime_error("Unable to load GLB: " + error);
  if (!warning.empty()) std::cerr << "GLB warning: " << warning << '\n';

  std::vector<GltfVertex> vertices;
  const tinygltf::Scene &scene = model.scenes[model.defaultScene >= 0 ? model.defaultScene : 0];
  for (int nodeIndex : scene.nodes) visitNodes(model, nodeIndex, glm::mat4(1.0f), vertices);
  if (vertices.empty()) throw std::runtime_error("GLB contains no triangles.");

  glm::vec3 minimum(std::numeric_limits<float>::max());
  glm::vec3 maximum(std::numeric_limits<float>::lowest());
  for (const GltfVertex &vertex : vertices) {
    minimum = glm::min(minimum, vertex.position);
    maximum = glm::max(maximum, vertex.position);
  }
  glm::vec3 center = (minimum + maximum) * 0.5f;
  float scale = 4.0f / glm::max(glm::max(maximum.x - minimum.x, maximum.y - minimum.y), maximum.z - minimum.z);

  if (!glfwInit()) throw std::runtime_error("GLFW initialization failed.");
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
  GLFWwindow *window = glfwCreateWindow(1200, 800, "Don Quixote Plushie", nullptr, nullptr);
  if (!window) throw std::runtime_error("Unable to create window.");
  glfwMakeContextCurrent(window);
  glewExperimental = GL_TRUE;
  if (glewInit() != GLEW_OK) throw std::runtime_error("GLEW initialization failed.");
  glEnable(GL_DEPTH_TEST);
  glEnable(GL_CULL_FACE);
  glCullFace(GL_BACK);

  GLuint vao = 0, vbo = 0;
  glGenVertexArrays(1, &vao);
  glGenBuffers(1, &vbo);
  glBindVertexArray(vao);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GltfVertex)), vertices.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), reinterpret_cast<void *>(offsetof(GltfVertex, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), reinterpret_cast<void *>(offsetof(GltfVertex, normal)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), reinterpret_cast<void *>(offsetof(GltfVertex, texcoord)));
  glBindVertexArray(0);

  GLuint program = createProgram(assetDirectory);
  GLuint texture = loadTexture(model);
  GLint modelLocation = glGetUniformLocation(program, "modelMatrix");
  GLint viewLocation = glGetUniformLocation(program, "viewMatrix");
  GLint projectionLocation = glGetUniformLocation(program, "projectionMatrix");
  GLint cameraLocation = glGetUniformLocation(program, "cameraPosition");
  GLint textureLocation = glGetUniformLocation(program, "baseTexture");
  GLint mirrorTextureLocation = glGetUniformLocation(program, "mirrorTexture");
  GLint mirrorModeLocation = glGetUniformLocation(program, "mirrorMode");

  const float mirrorZ = -3.2f;
  std::vector<GltfVertex> mirrorVertices{
    { { -5.0f, -2.5f, mirrorZ }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f } },
    { { 5.0f, -2.5f, mirrorZ }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f } },
    { { 5.0f, 3.5f, mirrorZ }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f } },
    { { -5.0f, -2.5f, mirrorZ }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f } },
    { { 5.0f, 3.5f, mirrorZ }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 1.0f } },
    { { -5.0f, 3.5f, mirrorZ }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f } }
  };

  GLuint mirrorVao = 0, mirrorVbo = 0;
  glGenVertexArrays(1, &mirrorVao);
  glGenBuffers(1, &mirrorVbo);
  glBindVertexArray(mirrorVao);
  glBindBuffer(GL_ARRAY_BUFFER, mirrorVbo);
  glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mirrorVertices.size() * sizeof(GltfVertex)), mirrorVertices.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), reinterpret_cast<void *>(offsetof(GltfVertex, position)));
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), reinterpret_cast<void *>(offsetof(GltfVertex, normal)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(GltfVertex), reinterpret_cast<void *>(offsetof(GltfVertex, texcoord)));
  glBindVertexArray(0);

  constexpr int mirrorSize = 1024;
  GLuint mirrorFramebuffer = 0, mirrorDepth = 0, mirrorTextureId = 0;
  glGenFramebuffers(1, &mirrorFramebuffer);
  glGenTextures(1, &mirrorTextureId);
  glBindTexture(GL_TEXTURE_2D, mirrorTextureId);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, mirrorSize, mirrorSize, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glGenRenderbuffers(1, &mirrorDepth);
  glBindRenderbuffer(GL_RENDERBUFFER, mirrorDepth);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, mirrorSize, mirrorSize);
  glBindFramebuffer(GL_FRAMEBUFFER, mirrorFramebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mirrorTextureId, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, mirrorDepth);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    throw std::runtime_error("Mirror framebuffer is incomplete.");
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  glm::vec3 cameraPosition(0.0f, 0.8f, 7.0f);
  double previousTime = glfwGetTime();
  while (!glfwWindowShouldClose(window)) {
    double now = glfwGetTime();
    float deltaTime = static_cast<float>(std::min(now - previousTime, 0.1));
    previousTime = now;
    float movement = 3.0f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) cameraPosition.z -= movement;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) cameraPosition.z += movement;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) cameraPosition.x -= movement;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) cameraPosition.x += movement;
    if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) cameraPosition.y -= movement;
    if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) cameraPosition.y += movement;
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, GLFW_TRUE);

    int width = 0, height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(0.055f, 0.065f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::mat4 modelMatrix = glm::translate(glm::mat4(1.0f), -center);
    modelMatrix = glm::scale(modelMatrix, glm::vec3(scale));
    glm::mat4 view = glm::lookAt(cameraPosition, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 projection = glm::perspective(glm::radians(50.0f), width > 0 ? static_cast<float>(width) / height : 1.0f, 0.05f, 100.0f);

    glBindFramebuffer(GL_FRAMEBUFFER, mirrorFramebuffer);
    glViewport(0, 0, mirrorSize, mirrorSize);
    glClearColor(0.055f, 0.065f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glm::vec3 reflectedCamera(cameraPosition.x, cameraPosition.y, 2.0f * mirrorZ - cameraPosition.z);
    glm::vec3 reflectedTarget(0.0f, 0.0f, 2.0f * mirrorZ);
    glm::mat4 reflectedView = glm::lookAt(reflectedCamera, reflectedTarget, glm::vec3(0.0f, 1.0f, 0.0f));

    glUseProgram(program);
    glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(modelMatrix));
    glUniformMatrix4fv(viewLocation, 1, GL_FALSE, glm::value_ptr(reflectedView));
    glUniformMatrix4fv(projectionLocation, 1, GL_FALSE, glm::value_ptr(projection));
    glUniform3fv(cameraLocation, 1, glm::value_ptr(reflectedCamera));
    glUniform1i(mirrorModeLocation, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(textureLocation, 0);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glBindVertexArray(0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.055f, 0.065f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glUseProgram(program);
    glUniformMatrix4fv(modelLocation, 1, GL_FALSE, glm::value_ptr(modelMatrix));
    glUniformMatrix4fv(viewLocation, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(projectionLocation, 1, GL_FALSE, glm::value_ptr(projection));
    glUniform3fv(cameraLocation, 1, glm::value_ptr(cameraPosition));
    glUniform1i(mirrorModeLocation, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(textureLocation, 0);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));

    glUniform1i(mirrorModeLocation, 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, mirrorTextureId);
    glUniform1i(mirrorTextureLocation, 1);
    glBindVertexArray(mirrorVao);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(mirrorVertices.size()));
    glBindVertexArray(0);

    glfwSwapBuffers(window);
    glfwPollEvents();
  }

  glDeleteTextures(1, &mirrorTextureId);
  glDeleteTextures(1, &texture);
  glDeleteRenderbuffers(1, &mirrorDepth);
  glDeleteFramebuffers(1, &mirrorFramebuffer);
  glDeleteProgram(program);
  glDeleteBuffers(1, &mirrorVbo);
  glDeleteVertexArrays(1, &mirrorVao);
  glDeleteBuffers(1, &vbo);
  glDeleteVertexArrays(1, &vao);
  glfwTerminate();
  return 0;
}
