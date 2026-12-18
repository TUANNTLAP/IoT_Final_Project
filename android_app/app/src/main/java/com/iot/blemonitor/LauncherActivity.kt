package com.iot.blemonitor

import android.content.Intent
import android.os.Bundle
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import com.iot.blemonitor.databinding.ActivityLauncherBinding
import com.iot.blemonitor.ips.ui.IndoorActivity

/** Màn hình chọn chế độ: Câu 1 (MainActivity giữ nguyên) hoặc Câu 2 (định vị trong nhà). */
class LauncherActivity : AppCompatActivity() {

    private lateinit var binding: ActivityLauncherBinding

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityLauncherBinding.inflate(layoutInflater)
        setContentView(binding.root)

        ViewCompat.setOnApplyWindowInsetsListener(binding.scrollRoot) { view, insets ->
            val bars = insets.getInsets(WindowInsetsCompat.Type.systemBars())
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            insets
        }

        binding.cardCau1.setOnClickListener {
            startActivity(Intent(this, MainActivity::class.java))
        }
        binding.cardCau2.setOnClickListener {
            startActivity(Intent(this, IndoorActivity::class.java))
        }
    }
}
