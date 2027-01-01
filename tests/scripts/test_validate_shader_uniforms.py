"""Regression cases for backend uniform validation. Run with Python's unittest."""

import io
import runpy
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "validate_shader_uniforms.py"
validate = runpy.run_path(str(SCRIPT))["main"]


class ShaderUniformTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.shader = self.root / "assets/shaders/include/lighting.glsl"
        self.backend = self.root / "render/backend/pipelines/lighting.h"
        self.shader.parent.mkdir(parents=True)
        self.backend.parent.mkdir(parents=True)

    def check(self, expected):
        output = io.StringIO()
        with redirect_stdout(output):
            result = validate(self.root)
        self.assertEqual(result, expected, output.getvalue())
        return output.getvalue()

    def test_missing_or_empty_inputs_fail(self):
        self.check(1)
        self.shader.write_text("uniform vec3 u_color;")
        self.backend.write_text('// shader.set_uniform("u_color", color);')
        self.check(1)
        self.shader.write_text("/* uniform vec3 u_color; */")
        self.backend.write_text('shader.set_uniform("u_color", color);')
        self.check(1)

    def test_split_backend_and_embedded_shaders(self):
        self.shader.write_text(
            "uniform highp vec3 u_color, u_lights[MAX_LIGHTS * 2];\n"
            "uniform mat4 u_view_proj;\n"
        )
        self.backend.write_text(
            'shader.uniform_handle(\n  "u_color");\n'
            'shader.set_uniform(QStringLiteral("u_lights[%1]").arg(i), value);\n'
            'required("u_lights[0]");\n'
            'find_shared(m_color, "u_view_proj");\n'
            'shader.optional_uniform_handle("u_missing_variant");\n'
            '/* shader.set_uniform("u_unused", 1); */\n'
        )
        self.backend.with_suffix(".cpp").write_text(
            'auto shader = R"glsl(uniform float u_fade;)glsl";\n'
            'program.setUniformValue("u_fade", alpha);\n'
            'program.setUniformValueArray("u_lights", values, count);\n'
        )
        self.assertIn("Checked 7 literal lookups", self.check(0))

    def test_unknown_and_misspelled_uniforms_report_files_and_lines(self):
        self.shader.write_text("uniform mat4 u_view_proj; // uniform float u_invented;")
        self.backend.write_text(
            'shader.uniform_handle("u_viewProj");\n'
            'shader.optional_uniform_handle("u_viewPROJ");\n'
            'shader.set_uniform(\n  "u_invented", 1);\n'
        )
        output = self.check(1)
        self.assertIn("render/backend/pipelines/lighting.h:1:", output)
        self.assertIn("lighting.h:2:", output)
        self.assertIn("lighting.h:4:", output)
        self.assertIn("u_invented", output)
        self.assertEqual(output.count("did you mean 'u_view_proj'"), 2)


if __name__ == "__main__":
    unittest.main()
