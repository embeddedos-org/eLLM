"""
eosllm-server reads request keys from the top-level JSON object only.
"""
import json
import os
import tempfile
import unittest

from tests.functional.engine_harness import Server, write_model


class ServerJsonKeys(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.tmp.cleanup)
        cls.path = write_model(os.path.join(cls.tmp.name, "m.gguf"))
        cls.srv = Server()
        cls.addClassCleanup(cls.srv.close)

    def post(self, template):
        return self.srv.generate(template.replace("MODEL", self.path).encode())

    def assert_continues_a(self, template):
        status, events = self.post(template)
        self.assertEqual(status, 200, template)
        self.assertEqual(events[0], ("token", b'{"t":"b","i":3}'), template)

    def test_value_equal_to_a_key(self):
        self.assert_continues_a(
            '{"note":"prompt","model":"MODEL","prompt":"a","max_tokens":1}')

    def test_nested_keys_are_ignored(self):
        self.assert_continues_a(
            '{"x":{"prompt":"b","y":["}",{"prompt":"b"}]},'
            '"model":"MODEL","prompt":"a","max_tokens":1}')

    def test_escaped_quote_in_a_value(self):
        self.assert_continues_a(
            '{"note":"\\"prompt\\":\\"b\\"","model":"MODEL",'
            '"prompt":"a","max_tokens":1}')

    def test_any_json_whitespace(self):
        self.assert_continues_a(
            '\r\n{\r\n\t"model"\r\n:\r\n"MODEL",\r\n"prompt" :\r\n"a",'
            '"max_tokens"\n:\r\n1\r\n}\r\n')

    def test_body_that_is_not_an_object(self):
        for body in ('garbage "prompt":"a"', '["prompt","a"]', '"prompt":"a"',
                     '{"prompt"', '{"x":', '{"x":"unterminated'):
            with self.subTest(body=body):
                self.assertEqual(self.post(body)[0], 400)


if __name__ == "__main__":
    unittest.main()
