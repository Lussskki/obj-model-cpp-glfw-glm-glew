#include <GLFW/glfw3.h>
#include <cmath>
#include <vector>
#include <string>
#include <iostream>

// TinyObjLoader
#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

// stb_image
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

// Globals
std::vector<int> face_material_ids;
std::vector<int> face_vertex_counts;
std::vector<tinyobj::material_t> materials;
std::vector<GLuint> material_textures;

float posX = 0.0f, posZ = 5.0f;
float posY = 0.0f;
float jumpSpeed = 0.2f;
float gravity = 0.01f;
bool isJumping = false;

float speed = 0.1f;
float angleY = 0.0f;
float mouseSensitivity = 0.005f;

struct Vertex {
    float x, y, z;
    float u, v;
};

std::vector<Vertex> vertices;
std::vector<unsigned int> indices;

// ===================== TEXTURE LOADER =====================
GLuint loadTexture(const std::string& filename) {
    int width, height, nrChannels;
    unsigned char* data = stbi_load(filename.c_str(), &width, &height, &nrChannels, 0);
    if (!data) {
        std::cout << "Failed to load texture: " << filename << std::endl;
        return 0;
    }

    GLuint texID = 0;
    glGenTextures(1, &texID);
    glBindTexture(GL_TEXTURE_2D, texID);

    GLenum format = GL_RGBA;
    if (nrChannels == 3) format = GL_RGB;
    else if (nrChannels == 4) format = GL_RGBA;

    glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    stbi_image_free(data);
    return texID;
}

void loadMaterialTextures(const std::string& base_dir) {
    material_textures.clear();
    material_textures.resize(materials.size(), 0);

    for (size_t i = 0; i < materials.size(); i++) {
        if (!materials[i].diffuse_texname.empty()) {
            std::string texPath = base_dir + materials[i].diffuse_texname;
            material_textures[i] = loadTexture(texPath);
            if (material_textures[i] != 0) {
                std::cout << "Loaded texture for material " << i << ": " << texPath << std::endl;
            }
            else {
                std::cout << "Texture for material " << i << " failed to load: " << texPath << std::endl;
            }
        }
    }
}

// ===================== DRAW MODEL =====================
void drawModel() {
    // Use client-side immediate mode (legacy OpenGL) — keep consistent with your code.
    // We'll draw each face using triangle fan triangulation so we handle faces with >3 verts safely.
    glEnable(GL_DEPTH_TEST);

    size_t index_offset = 0;
    for (size_t f = 0; f < face_material_ids.size(); ++f) {
        int mat_id = face_material_ids[f];
        int fv = 3;
        if (f < face_vertex_counts.size()) fv = face_vertex_counts[f];

        // Choose textured or colored rendering
        bool hasTexture = (mat_id >= 0 && (size_t)mat_id < material_textures.size() && material_textures[mat_id] != 0);

        if (hasTexture) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, material_textures[mat_id]);
            glColor3f(1.0f, 1.0f, 1.0f); // ensure white color when textured
        }
        else {
            // disable texturing and use diffuse color if available
            glDisable(GL_TEXTURE_2D);
            if (mat_id >= 0 && (size_t)mat_id < materials.size()) {
                float r = materials[mat_id].diffuse[0];
                float g = materials[mat_id].diffuse[1];
                float b = materials[mat_id].diffuse[2];
                glColor3f(r, g, b);
            }
            else {
                glColor3f(1.0f, 1.0f, 1.0f);
            }
        }

        // triangulate the face with a fan (0, i, i+1)
        if (fv >= 3) {
            for (int t = 1; t <= fv - 2; ++t) {
                glBegin(GL_TRIANGLES);
                // three indices: base, base + t, base + t + 1
                int idx0 = (int)indices[index_offset + 0];
                int idx1 = (int)indices[index_offset + t];
                int idx2 = (int)indices[index_offset + t + 1];

                // defensive checks
                if (idx0 < 0 || idx0 >= (int)vertices.size() ||
                    idx1 < 0 || idx1 >= (int)vertices.size() ||
                    idx2 < 0 || idx2 >= (int)vertices.size()) {
                    glEnd();
                    continue;
                }

                Vertex v0 = vertices[idx0];
                Vertex v1 = vertices[idx1];
                Vertex v2 = vertices[idx2];

                if (hasTexture) {
                    // flip V because many OBJ exporters use top-left origin
                    glTexCoord2f(v0.u, 1.0f - v0.v); glVertex3f(v0.x, v0.y, v0.z);
                    glTexCoord2f(v1.u, 1.0f - v1.v); glVertex3f(v1.x, v1.y, v1.z);
                    glTexCoord2f(v2.u, 1.0f - v2.v); glVertex3f(v2.x, v2.y, v2.z);
                }
                else {
                    glVertex3f(v0.x, v0.y, v0.z);
                    glVertex3f(v1.x, v1.y, v1.z);
                    glVertex3f(v2.x, v2.y, v2.z);
                }
                glEnd();
            }
        }

        index_offset += fv;
    }

    // restore defaults
    glBindTexture(GL_TEXTURE_2D, 0);
    glColor3f(1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}

// ===================== LOAD MODEL =====================
bool loadModel(const std::string& objPath, const std::string& base_dir) {
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::string warn, err;

    materials.clear();
    face_material_ids.clear();
    face_vertex_counts.clear();
    vertices.clear();
    indices.clear();

    if (!tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err,
        objPath.c_str(), base_dir.c_str())) {
        std::cout << "Failed to load " << objPath << ": " << err << std::endl;
        return false;
    }

    // iterate shapes and faces
    for (const auto& shape : shapes) {
        size_t index_offset = 0;
        for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); ++f) {
            int fv = shape.mesh.num_face_vertices[f];
            face_vertex_counts.push_back(fv);

            for (size_t v = 0; v < (size_t)fv; ++v) {
                tinyobj::index_t idx = shape.mesh.indices[index_offset + v];

                Vertex vert;
                if (idx.vertex_index >= 0 && (size_t)idx.vertex_index * 3 + 2 < attrib.vertices.size()) {
                    vert.x = attrib.vertices[3 * idx.vertex_index + 0];
                    vert.y = attrib.vertices[3 * idx.vertex_index + 1];
                    vert.z = attrib.vertices[3 * idx.vertex_index + 2];
                }
                else {
                    vert.x = vert.y = vert.z = 0.0f;
                }

                if (idx.texcoord_index >= 0 && (size_t)idx.texcoord_index * 2 + 1 < attrib.texcoords.size()) {
                    vert.u = attrib.texcoords[2 * idx.texcoord_index + 0];
                    vert.v = attrib.texcoords[2 * idx.texcoord_index + 1];
                }
                else {
                    vert.u = vert.v = 0.0f;
                }

                vertices.push_back(vert);
                indices.push_back((unsigned int)vertices.size() - 1);
            }

            // material id per face (can be -1)
            int mat_id = -1;
            if (shape.mesh.material_ids.size() > f) {
                mat_id = shape.mesh.material_ids[f];
            }
            face_material_ids.push_back(mat_id);

            index_offset += fv;
        }
    }

    std::cout << "Loaded model: " << objPath << " with " << materials.size() << " materials." << std::endl;
    return true;
}

// ===================== MOUSE CALLBACK =====================
void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    static double lastX = 0.0;
    static bool first = true;
    if (first) {
        lastX = xpos;
        first = false;
    }
    double dx = xpos - lastX;
    angleY -= dx * mouseSensitivity;
    lastX = xpos;
}


// ===================== MAIN =====================
int main() {
    if (!glfwInit()) {
        std::cerr << "glfwInit failed\n";
        return -1;
    }

    GLFWwindow* window = glfwCreateWindow(800, 600, "model-obj", NULL, NULL);
    if (!window) {
        std::cerr << "glfwCreateWindow failed\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);

    glEnable(GL_DEPTH_TEST);

    std::string base_dir = "C:\\Users\\Luka\\source\\repos\\SimpleScene\\SimpleScene\\";
    std::string objFile = base_dir + "qilin.obj";

    if (!loadModel(objFile, base_dir)) {
        glfwTerminate();
        return -1;
    }

    loadMaterialTextures(base_dir);

    //glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    //glfwSetCursorPosCallback(window, mouse_callback);

    // simple clear color
    glClearColor(0.2f, 0.25f, 0.3f, 1.0f);

    while (!glfwWindowShouldClose(window)) {
        // input
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) angleY += 0.05f;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) angleY -= 0.05f;

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
            posX += sin(angleY) * speed;
            posZ += cos(angleY) * speed;
        }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
            posX -= sin(angleY) * speed;
            posZ -= cos(angleY) * speed;
        }

        if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && !isJumping) {
            isJumping = true;
        }
        if (isJumping) {
            posY += jumpSpeed;
            jumpSpeed -= gravity;
            if (posY <= 0) {
                posY = 0;
                isJumping = false;
                jumpSpeed = 0.2f;
            }
        }

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Projection
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float aspect = 800.0f / 600.0f;
        float fov = 60.0f * 3.14159f / 180.0f;
        float near = 0.1f, far = 100.0f;
        float top = tan(fov / 2) * near;
        float bottom = -top;
        float right = top * aspect;
        float left = -right;
        glFrustum(left, right, bottom, top, near, far);

        // Camera
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslatef(0, -2, -10);

        glPushMatrix();
        glTranslatef(-posX, -posY, -posZ);
        glRotatef(angleY * 180.0f / 3.14159f, 0, 1, 0);
        glScalef(0.001f, 0.001f, 0.001f);
        drawModel();
        glPopMatrix();

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // cleanup textures
    for (GLuint t : material_textures) {
        if (t != 0) glDeleteTextures(1, &t);
    }

    glfwTerminate();
    return 0;
}
